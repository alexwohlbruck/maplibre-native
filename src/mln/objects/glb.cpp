#include <mln/objects/glb.hpp>

#include <mln/util/rapidjson.hpp>

#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace mln {
namespace objects {

namespace {

constexpr uint32_t magic = 0x46546c67;
constexpr uint32_t chunkJSON = 0x4e4f534a;
constexpr uint32_t chunkBIN = 0x004e4942;

using Matrix = std::array<double, 16>;

uint32_t u32(std::string_view bytes, std::size_t at) {
    if (at + 4 > bytes.size()) throw std::runtime_error("not a GLB");
    uint32_t value;
    std::memcpy(&value, bytes.data() + at, 4);
    return value;
}

Matrix identity() {
    return {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
}

Matrix multiply(const Matrix& a, const Matrix& b) {
    Matrix out{};
    for (int c = 0; c < 4; c++)
        for (int r = 0; r < 4; r++)
            for (int k = 0; k < 4; k++) out[c * 4 + r] += a[k * 4 + r] * b[c * 4 + k];
    return out;
}

template <std::size_t N>
std::array<double, N> numbers(const JSValue& node, const char* key, std::array<double, N> fallback) {
    if (!node.HasMember(key)) return fallback;
    const auto& value = node[key];
    if (!value.IsArray() || value.Size() < N) return fallback;
    std::array<double, N> out{};
    for (rapidjson::SizeType i = 0; i < N; i++) out[i] = value[i].IsNumber() ? value[i].GetDouble() : 0;
    return out;
}

Matrix nodeMatrix(const JSValue& node) {
    if (node.HasMember("matrix")) return numbers<16>(node, "matrix", identity());
    const auto [tx, ty, tz] = numbers<3>(node, "translation", {0, 0, 0});
    const auto [x, y, z, w] = numbers<4>(node, "rotation", {0, 0, 0, 1});
    const auto [sx, sy, sz] = numbers<3>(node, "scale", {1, 1, 1});
    Matrix m = identity();
    const double x2 = x + x, y2 = y + y, z2 = z + z;
    const double xx = x * x2, xy = x * y2, xz = x * z2;
    const double yy = y * y2, yz = y * z2, zz = z * z2;
    const double wx = w * x2, wy = w * y2, wz = w * z2;
    m[0] = (1 - (yy + zz)) * sx;
    m[1] = (xy + wz) * sx;
    m[2] = (xz - wy) * sx;
    m[4] = (xy - wz) * sy;
    m[5] = (1 - (xx + zz)) * sy;
    m[6] = (yz + wx) * sy;
    m[8] = (xz + wy) * sz;
    m[9] = (yz - wx) * sz;
    m[10] = (1 - (xx + yy)) * sz;
    m[12] = tx;
    m[13] = ty;
    m[14] = tz;
    return m;
}

int componentsPer(std::string_view type) {
    if (type == "SCALAR") return 1;
    if (type == "VEC2") return 2;
    if (type == "VEC3") return 3;
    if (type == "VEC4") return 4;
    return 0;
}

std::size_t componentSize(int componentType) {
    switch (componentType) {
        case 5120:
        case 5121:
            return 1;
        case 5122:
        case 5123:
            return 2;
        case 5125:
        case 5126:
            return 4;
        default:
            throw std::runtime_error("unknown component type " + std::to_string(componentType));
    }
}

double component(const char* at, int componentType) {
    switch (componentType) {
        case 5120:
            return *reinterpret_cast<const int8_t*>(at);
        case 5121:
            return *reinterpret_cast<const uint8_t*>(at);
        case 5122: {
            int16_t v;
            std::memcpy(&v, at, 2);
            return v;
        }
        case 5123: {
            uint16_t v;
            std::memcpy(&v, at, 2);
            return v;
        }
        case 5125: {
            uint32_t v;
            std::memcpy(&v, at, 4);
            return v;
        }
        default: {
            float v;
            std::memcpy(&v, at, 4);
            return v;
        }
    }
}

struct Reader {
    const JSDocument& json;
    std::string_view bin;

    /// An accessor's values, as the web's typed-array view reads them.
    std::vector<double> read(int index) const {
        const auto& accessors = json["accessors"];
        if (!accessors.IsArray() || index < 0 || static_cast<rapidjson::SizeType>(index) >= accessors.Size()) {
            throw std::runtime_error("GLB accessor out of range");
        }
        const auto& accessor = accessors[index];
        if (accessor.HasMember("sparse")) throw std::runtime_error("sparse accessors are not supported");
        const auto& view = json["bufferViews"][accessor["bufferView"].GetInt()];
        const int componentType = accessor["componentType"].GetInt();
        const std::size_t size = componentSize(componentType);
        const int per = componentsPer(accessor["type"].GetString());
        if (view.HasMember("byteStride") && view["byteStride"].GetUint() != size * per) {
            throw std::runtime_error("interleaved accessors are not supported");
        }
        const std::size_t offset = (view.HasMember("byteOffset") ? view["byteOffset"].GetUint() : 0) +
                                   (accessor.HasMember("byteOffset") ? accessor["byteOffset"].GetUint() : 0);
        const std::size_t count = accessor["count"].GetUint() * static_cast<std::size_t>(per);
        if (offset + count * size > bin.size()) throw std::runtime_error("GLB accessor overruns its buffer");
        std::vector<double> out(count);
        for (std::size_t i = 0; i < count; i++) out[i] = component(bin.data() + offset + i * size, componentType);
        return out;
    }
};

} // namespace

GlbModel parseGlb(std::string_view bytes) {
    if (u32(bytes, 0) != magic) throw std::runtime_error("not a GLB");
    if (u32(bytes, 4) != 2) throw std::runtime_error("GLB version must be 2");

    JSDocument json;
    bool haveJSON = false;
    std::string_view bin;
    std::size_t at = 12;
    while (at + 8 <= bytes.size()) {
        const uint32_t length = u32(bytes, at);
        const uint32_t type = u32(bytes, at + 4);
        if (at + 8 + length > bytes.size()) break;
        const auto body = bytes.substr(at + 8, length);
        if (type == chunkJSON) {
            json.Parse<rapidjson::kParseFullPrecisionFlag>(body.data(), body.size());
            if (json.HasParseError() || !json.IsObject()) throw std::runtime_error("GLB JSON chunk is not JSON");
            haveJSON = true;
        } else if (type == chunkBIN) {
            bin = body;
        }
        at += 8 + length + ((4 - (length % 4)) % 4);
    }
    if (!haveJSON || bin.data() == nullptr) throw std::runtime_error("GLB is missing its JSON or BIN chunk");

    const Reader reader{json, bin};
    GlbModel model;
    constexpr double inf = std::numeric_limits<double>::infinity();
    std::array<double, 3> min{inf, inf, inf}, max{-inf, -inf, -inf};
    const auto& nodes = json["nodes"];

    const auto visit = [&](auto& self, int index, const Matrix& parent) -> void {
        const auto& node = nodes[index];
        const Matrix world = multiply(parent, nodeMatrix(node));
        if (node.HasMember("mesh")) {
            const auto& mesh = json["meshes"][node["mesh"].GetInt()];
            if (mesh.HasMember("primitives")) {
                for (const auto& primitive : mesh["primitives"].GetArray()) {
                    if (primitive.HasMember("mode") && primitive["mode"].GetInt() != 4) {
                        throw std::runtime_error("only triangle primitives are supported");
                    }
                    const auto& attributes = primitive["attributes"];
                    if (!attributes.HasMember("POSITION")) throw std::runtime_error("primitive has no POSITION");
                    const auto raw = reader.read(attributes["POSITION"].GetInt());
                    const auto rawNormal = attributes.HasMember("NORMAL") ? reader.read(attributes["NORMAL"].GetInt())
                                                                          : std::vector<double>{};
                    const std::size_t count = raw.size() / 3;
                    GlbPrimitive out;
                    out.position.resize(raw.size());
                    out.normal.resize(raw.size());
                    for (std::size_t i = 0; i < count; i++) {
                        const double x = raw[i * 3], y = raw[i * 3 + 1], z = raw[i * 3 + 2];
                        const std::array<double, 3> p{world[0] * x + world[4] * y + world[8] * z + world[12],
                                                      world[1] * x + world[5] * y + world[9] * z + world[13],
                                                      world[2] * x + world[6] * y + world[10] * z + world[14]};
                        for (int c = 0; c < 3; c++) {
                            out.position[i * 3 + c] = static_cast<float>(p[c]);
                            min[c] = std::min(min[c], p[c]);
                            max[c] = std::max(max[c], p[c]);
                        }
                        if (rawNormal.size() >= (i + 1) * 3) {
                            const double nx = rawNormal[i * 3], ny = rawNormal[i * 3 + 1], nz = rawNormal[i * 3 + 2];
                            std::array<double, 3> n{world[0] * nx + world[4] * ny + world[8] * nz,
                                                    world[1] * nx + world[5] * ny + world[9] * nz,
                                                    world[2] * nx + world[6] * ny + world[10] * nz};
                            double length = std::hypot(n[0], n[1], n[2]);
                            if (length == 0) length = 1;
                            for (int c = 0; c < 3; c++) out.normal[i * 3 + c] = static_cast<float>(n[c] / length);
                        }
                    }
                    if (primitive.HasMember("indices")) {
                        for (const double i : reader.read(primitive["indices"].GetInt())) {
                            out.index.push_back(static_cast<uint32_t>(i));
                        }
                    } else {
                        for (std::size_t i = 0; i < count; i++) out.index.push_back(static_cast<uint32_t>(i));
                    }
                    if (primitive.HasMember("material") && json.HasMember("materials")) {
                        const auto& material = json["materials"][primitive["material"].GetInt()];
                        if (material.HasMember("name") && material["name"].IsString()) {
                            out.material = material["name"].GetString();
                        }
                        if (material.HasMember("pbrMetallicRoughness")) {
                            const auto factor = numbers<4>(
                                material["pbrMetallicRoughness"], "baseColorFactor", {1, 1, 1, 1});
                            for (int c = 0; c < 4; c++) out.color[c] = static_cast<float>(factor[c]);
                        }
                    }
                    model.primitives.push_back(std::move(out));
                }
            }
        }
        if (node.HasMember("children")) {
            for (const auto& child : node["children"].GetArray()) self(self, child.GetInt(), world);
        }
    };

    std::vector<int> roots;
    const int sceneIndex = json.HasMember("scene") ? json["scene"].GetInt() : 0;
    if (json.HasMember("scenes") && json["scenes"].IsArray() &&
        static_cast<rapidjson::SizeType>(sceneIndex) < json["scenes"].Size() &&
        json["scenes"][sceneIndex].HasMember("nodes")) {
        for (const auto& root : json["scenes"][sceneIndex]["nodes"].GetArray()) roots.push_back(root.GetInt());
    } else if (nodes.IsArray()) {
        for (rapidjson::SizeType i = 0; i < nodes.Size(); i++) roots.push_back(static_cast<int>(i));
    }
    for (const int root : roots) visit(visit, root, identity());

    if (model.primitives.empty()) throw std::runtime_error("GLB has no primitives");
    for (int c = 0; c < 3; c++) {
        model.min[c] = static_cast<float>(min[c]);
        model.max[c] = static_cast<float>(max[c]);
    }
    return model;
}

std::map<std::string, std::string_view> unpackModels(std::string_view pack) {
    const uint32_t headerLength = u32(pack, 0);
    if (4 + static_cast<std::size_t>(headerLength) > pack.size()) throw std::runtime_error("model pack is truncated");
    JSDocument index;
    index.Parse(pack.data() + 4, headerLength);
    if (index.HasParseError() || !index.IsObject()) throw std::runtime_error("model pack index is not JSON");
    const std::size_t start = 4 + headerLength;
    std::map<std::string, std::string_view> files;
    for (const auto& entry : index.GetObject()) {
        const auto& range = entry.value;
        if (!range.IsArray() || range.Size() != 2) throw std::runtime_error("model pack index is malformed");
        const std::size_t offset = range[0].GetUint64();
        const std::size_t length = range[1].GetUint64();
        if (start + offset + length > pack.size()) throw std::runtime_error("model pack is truncated");
        files.emplace(entry.name.GetString(), pack.substr(start + offset, length));
    }
    return files;
}

} // namespace objects
} // namespace mln
