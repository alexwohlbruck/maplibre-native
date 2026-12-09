#include <mln/util/image.hpp>
#include <mln/util/string.hpp>

#include <zlib.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "attach_env.hpp"
#include "bitmap_factory.hpp"

namespace mln {

namespace {

uint32_t readBE32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

uint8_t paethPredictor(int a, int b, int c) {
    const int p = a + b - c;
    const int pa = std::abs(p - a);
    const int pb = std::abs(p - b);
    const int pc = std::abs(p - c);
    if (pa <= pb && pa <= pc) return static_cast<uint8_t>(a);
    return static_cast<uint8_t>(pb <= pc ? b : c);
}

struct InflateGuard {
    z_stream stream{};
    bool active = false;
    bool init() {
        if (inflateInit(&stream) != Z_OK) return false;
        active = true;
        return true;
    }
    ~InflateGuard() {
        if (active) inflateEnd(&stream);
    }
};

/// Fast native decode for 8-bit non-interlaced RGB/RGBA PNGs (e.g. Terrain-RGB DEM tiles),
/// avoiding JNI round-trips and Java Bitmap allocations on worker threads.
std::optional<PremultipliedImage> tryDecodePngFast(const std::string& input) {
    static constexpr uint8_t kSig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    if (input.size() < 33 || std::memcmp(input.data(), kSig, 8) != 0) return std::nullopt;

    const auto* bytes = reinterpret_cast<const uint8_t*>(input.data());
    const size_t total = input.size();
    size_t pos = 8;

    uint32_t width = 0, height = 0;
    uint8_t colorType = 0;
    bool haveIhdr = false;
    bool haveIend = false;
    size_t bpp = 0;
    size_t stride = 0;
    size_t rawSize = 0;

    std::vector<uint8_t> raw;
    InflateGuard z;
    int zStatus = Z_OK;

    while (pos + 12 <= total) {
        const uint32_t len = readBE32(bytes + pos);
        const uint8_t* type = bytes + pos + 4;
        pos += 8;
        if (len > total - pos - 4) return std::nullopt;
        const uint8_t* data = bytes + pos;
        pos += len + 4;

        if (std::memcmp(type, "IHDR", 4) == 0) {
            if (haveIhdr || len != 13) return std::nullopt;
            width = readBE32(data);
            height = readBE32(data + 4);
            const uint8_t bitDepth = data[8];
            colorType = data[9];
            const uint8_t compression = data[10];
            const uint8_t filter = data[11];
            const uint8_t interlace = data[12];
            if (width == 0 || height == 0 || width > 16384 || height > 16384) return std::nullopt;
            if (bitDepth != 8 || (colorType != 2 && colorType != 6) || compression != 0 || filter != 0 ||
                interlace != 0) {
                return std::nullopt;
            }
            bpp = colorType == 6 ? 4 : 3;
            stride = static_cast<size_t>(width) * bpp;
            rawSize = static_cast<size_t>(height) * (stride + 1);
            if (rawSize > 256ull * 1024 * 1024) return std::nullopt;
            raw.resize(rawSize);
            if (!z.init()) return std::nullopt;
            z.stream.next_out = raw.data();
            z.stream.avail_out = static_cast<uInt>(rawSize);
            haveIhdr = true;
        } else if (std::memcmp(type, "tRNS", 4) == 0) {
            return std::nullopt;
        } else if (std::memcmp(type, "IDAT", 4) == 0) {
            if (!haveIhdr) return std::nullopt;
            if (len == 0) continue;
            z.stream.next_in = const_cast<Bytef*>(data);
            z.stream.avail_in = static_cast<uInt>(len);
            while (z.stream.avail_in > 0 && zStatus != Z_STREAM_END) {
                zStatus = inflate(&z.stream, Z_NO_FLUSH);
                if (zStatus != Z_OK && zStatus != Z_STREAM_END) return std::nullopt;
                if (z.stream.avail_out == 0 && z.stream.avail_in > 0 && zStatus != Z_STREAM_END) return std::nullopt;
            }
        } else if (std::memcmp(type, "IEND", 4) == 0) {
            haveIend = true;
            break;
        }
    }

    if (!haveIhdr || !haveIend || zStatus != Z_STREAM_END || z.stream.total_out != rawSize) {
        return std::nullopt;
    }

    // Reconstruct filtered scanlines in place.
    for (uint32_t y = 0; y < height; y++) {
        uint8_t* row = raw.data() + static_cast<size_t>(y) * (stride + 1);
        const uint8_t filterType = row[0];
        uint8_t* cur = row + 1;
        const uint8_t* prev = y > 0 ? (cur - (stride + 1)) : nullptr;

        switch (filterType) {
            case 0:
                break;
            case 1:
                for (size_t x = bpp; x < stride; x++) {
                    cur[x] = static_cast<uint8_t>(cur[x] + cur[x - bpp]);
                }
                break;
            case 2:
                if (prev) {
                    for (size_t x = 0; x < stride; x++) {
                        cur[x] = static_cast<uint8_t>(cur[x] + prev[x]);
                    }
                }
                break;
            case 3:
                for (size_t x = 0; x < stride; x++) {
                    const int a = x >= bpp ? cur[x - bpp] : 0;
                    const int b = prev ? prev[x] : 0;
                    cur[x] = static_cast<uint8_t>(cur[x] + ((a + b) >> 1));
                }
                break;
            case 4:
                for (size_t x = 0; x < stride; x++) {
                    const int a = x >= bpp ? cur[x - bpp] : 0;
                    const int b = prev ? prev[x] : 0;
                    const int c = (prev && x >= bpp) ? prev[x - bpp] : 0;
                    cur[x] = static_cast<uint8_t>(cur[x] + paethPredictor(a, b, c));
                }
                break;
            default:
                return std::nullopt;
        }
    }

    PremultipliedImage image({width, height});
    uint8_t* dst = image.data.get();
    if (colorType == 2) {
        for (uint32_t y = 0; y < height; y++) {
            const uint8_t* src = raw.data() + static_cast<size_t>(y) * (stride + 1) + 1;
            uint8_t* out = dst + static_cast<size_t>(y) * width * 4;
            for (uint32_t x = 0; x < width; x++) {
                out[0] = src[0];
                out[1] = src[1];
                out[2] = src[2];
                out[3] = 255;
                src += 3;
                out += 4;
            }
        }
    } else {
        for (uint32_t y = 0; y < height; y++) {
            const uint8_t* src = raw.data() + static_cast<size_t>(y) * (stride + 1) + 1;
            uint8_t* out = dst + static_cast<size_t>(y) * width * 4;
            for (uint32_t x = 0; x < width; x++) {
                const uint8_t a = src[3];
                if (a == 255) {
                    std::memcpy(out, src, 4);
                } else if (a == 0) {
                    out[0] = out[1] = out[2] = out[3] = 0;
                } else {
                    out[0] = static_cast<uint8_t>((src[0] * a + 127) / 255);
                    out[1] = static_cast<uint8_t>((src[1] * a + 127) / 255);
                    out[2] = static_cast<uint8_t>((src[2] * a + 127) / 255);
                    out[3] = a;
                }
                src += 4;
                out += 4;
            }
        }
    }
    return image;
}

} // namespace

PremultipliedImage decodeImage(const std::string& string) {
    if (auto fast = tryDecodePngFast(string)) {
        return std::move(*fast);
    }

    auto env{android::AttachEnv()};

    auto array = jni::Array<jni::jbyte>::New(*env, string.size());
    jni::SetArrayRegion(*env, *array, 0, string.size(), reinterpret_cast<const signed char*>(string.data()));

    return android::Bitmap::GetImage(*env, android::BitmapFactory::DecodeByteArray(*env, array, 0, string.size()));
}

} // namespace mln
