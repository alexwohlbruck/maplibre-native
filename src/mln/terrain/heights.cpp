#include <mln/terrain/heights.hpp>

#include <algorithm>
#include <cmath>

namespace mln {
namespace terrain {

Heights decodeHeights(const PremultipliedImage& image, Tileset::RasterEncoding encoding) {
    const auto size = static_cast<int32_t>(image.size.width);
    Heights heights{.size = size, .data = std::vector<float>(static_cast<size_t>(size) * size)};
    const uint8_t* rgba = image.data.get();
    for (size_t i = 0; i < heights.data.size(); i++) {
        const double r = rgba[i * 4], g = rgba[i * 4 + 1], b = rgba[i * 4 + 2];
        heights.data[i] = static_cast<float>(encoding == Tileset::RasterEncoding::Mapbox
                                                 ? -10000 + (r * 65536 + g * 256 + b) * 0.1
                                                 : r * 256 + g + b / 256 - 32768);
    }
    return heights;
}

double sampleHeights(const Heights& h, double u, double v) {
    const auto last = static_cast<double>(h.size - 1);
    const double fx = std::min(last, std::max(0.0, u * h.size));
    const double fy = std::min(last, std::max(0.0, v * h.size));
    const auto x0 = static_cast<int32_t>(std::floor(fx));
    const auto y0 = static_cast<int32_t>(std::floor(fy));
    const int32_t x1 = std::min(h.size - 1, x0 + 1);
    const int32_t y1 = std::min(h.size - 1, y0 + 1);
    const double tx = fx - x0;
    const double ty = fy - y0;
    const auto at = [&](int32_t x, int32_t y) -> double {
        return h.data[static_cast<size_t>(y) * h.size + x];
    };
    const double top = at(x0, y0) * (1 - tx) + at(x1, y0) * tx;
    const double bottom = at(x0, y1) * (1 - tx) + at(x1, y1) * tx;
    return top * (1 - ty) + bottom * ty;
}

std::array<uint8_t, 3> packDEM(double metres, const std::array<float, 4>& unpack) {
    const double minScale = std::min({unpack[0], unpack[1], unpack[2]});
    // Math.round: halves go up
    const double scaled = std::floor((metres + unpack[3]) / minScale + 0.5);
    const auto channel = [&](float factor) {
        return static_cast<uint8_t>(static_cast<int64_t>(std::floor(scaled * minScale / factor)) % 256);
    };
    return {channel(unpack[0]), channel(unpack[1]), channel(unpack[2])};
}

} // namespace terrain
} // namespace mln
