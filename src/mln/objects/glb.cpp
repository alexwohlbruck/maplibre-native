#include <mln/objects/glb.hpp>

#include <mln/util/rapidjson.hpp>

#include <cmath>
#include <algorithm>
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

    const JSValue& accessor(int index) const {
        const auto& accessors = json["accessors"];
        if (!accessors.IsArray() || index < 0 || static_cast<rapidjson::SizeType>(index) >= accessors.Size()) {
            throw std::runtime_error("GLB accessor out of range");
        }
        return accessors[index];
    }

    /// An accessor's values, as the web's typed-array view reads them.
    std::vector<double> read(int index) const {
        const auto& accessor = this->accessor(index);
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

    std::vector<float> floats(int index) const {
        const auto values = read(index);
        return {values.begin(), values.end()};
    }

    /// Keyframes as the web's `toFloat`: floats as they are, normalised integers back to floats.
    std::vector<float> keyframes(int index) const {
        const auto& acc = accessor(index);
        const int componentType = acc["componentType"].GetInt();
        auto values = read(index);
        std::vector<float> out(values.size());
        if (componentType == 5126) {
            std::ranges::transform(values, out.begin(), [](double v) { return static_cast<float>(v); });
            return out;
        }
        if (!acc.HasMember("normalized") || !acc["normalized"].GetBool()) {
            throw std::runtime_error("animation keyframes must be float or normalised");
        }
        double divisor = 1;
        switch (componentType) {
            case 5120:
                divisor = 127;
                break;
            case 5121:
                divisor = 255;
                break;
            case 5122:
                divisor = 32767;
                break;
            case 5123:
                divisor = 65535;
                break;
            default:
                break;
        }
        std::ranges::transform(
            values, out.begin(), [&](double v) { return static_cast<float>(std::max(v / divisor, -1.0)); });
        return out;
    }
};

std::array<double, 3> transformPoint(const Matrix& m, double x, double y, double z) {
    return {m[0] * x + m[4] * y + m[8] * z + m[12],
            m[1] * x + m[5] * y + m[9] * z + m[13],
            m[2] * x + m[6] * y + m[10] * z + m[14]};
}

Matrix trsMatrix(const std::array<double, 3>& t, const std::array<double, 4>& r, const std::array<double, 3>& s) {
    const auto [tx, ty, tz] = t;
    const auto [x, y, z, w] = r;
    const auto [sx, sy, sz] = s;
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

int pathSize(GlbAnimation::Path path) {
    return path == GlbAnimation::Path::Rotation ? 4 : 3;
}

std::optional<GlbAnimation> readAnimation(const JSDocument& json, const Reader& reader) {
    if (!json.HasMember("animations") || !json["animations"].IsArray() || json["animations"].Empty()) return {};
    const auto& clip = json["animations"][0];
    if (!clip.HasMember("channels") || !clip["channels"].IsArray() || clip["channels"].Empty()) return {};
    GlbAnimation animation;
    if (json.HasMember("nodes") && json["nodes"].IsArray()) {
        const auto& nodes = json["nodes"];
        animation.nodes.resize(nodes.Size());
        for (rapidjson::SizeType i = 0; i < nodes.Size(); i++) {
            auto& node = animation.nodes[i];
            if (nodes[i].HasMember("matrix")) node.matrix = numbers<16>(nodes[i], "matrix", identity());
            node.translation = numbers<3>(nodes[i], "translation", {0, 0, 0});
            node.rotation = numbers<4>(nodes[i], "rotation", {0, 0, 0, 1});
            node.scale = numbers<3>(nodes[i], "scale", {1, 1, 1});
        }
        for (rapidjson::SizeType i = 0; i < nodes.Size(); i++) {
            if (!nodes[i].HasMember("children")) continue;
            for (const auto& child : nodes[i]["children"].GetArray()) {
                if (child.GetInt() >= 0 && static_cast<std::size_t>(child.GetInt()) < animation.nodes.size()) {
                    animation.nodes[child.GetInt()].parent = static_cast<int>(i);
                }
            }
        }
    }
    for (const auto& channel : clip["channels"].GetArray()) {
        if (!channel.HasMember("target") || !channel.HasMember("sampler")) return {};
        const auto& target = channel["target"];
        const std::string_view pathName = target.HasMember("path") ? target["path"].GetString() : "";
        GlbAnimation::Path path;
        if (pathName == "translation") {
            path = GlbAnimation::Path::Translation;
        } else if (pathName == "rotation") {
            path = GlbAnimation::Path::Rotation;
        } else if (pathName == "scale") {
            path = GlbAnimation::Path::Scale;
        } else {
            return {};
        }
        const auto& sampler = clip["samplers"][channel["sampler"].GetInt()];
        const std::string_view interpolation = sampler.HasMember("interpolation") ? sampler["interpolation"].GetString()
                                                                                  : "LINEAR";
        if (interpolation != "LINEAR" && interpolation != "STEP") return {};
        const int node = target.HasMember("node") ? target["node"].GetInt() : -1;
        if (node < 0 || static_cast<std::size_t>(node) >= animation.nodes.size() || animation.nodes[node].matrix) {
            continue;
        }
        GlbAnimation::Channel out{.node = node,
                                  .path = path,
                                  .step = interpolation == "STEP",
                                  .times = reader.keyframes(sampler["input"].GetInt()),
                                  .values = reader.keyframes(sampler["output"].GetInt())};
        if (out.times.empty() || out.values.size() != out.times.size() * pathSize(path)) return {};
        animation.channels.push_back(std::move(out));
    }
    if (animation.channels.empty()) return {};
    for (const auto& channel : animation.channels) {
        animation.duration = std::max(animation.duration, static_cast<double>(channel.times.back()));
        animation.joints.insert(channel.node);
    }
    return animation;
}

std::vector<double> slerp(const std::vector<double>& a, const std::vector<double>& b, double f) {
    double dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    const double sign = dot < 0 ? -1 : 1;
    dot *= sign;
    double ka = 1 - f;
    double kb = f * sign;
    if (dot < 0.9995) {
        const double theta = std::acos(dot);
        const double s = std::sin(theta);
        ka = std::sin((1 - f) * theta) / s;
        kb = (std::sin(f * theta) / s) * sign;
    }
    std::vector<double> q(4);
    for (int i = 0; i < 4; i++) q[i] = a[i] * ka + b[i] * kb;
    double length = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (length == 0) length = 1;
    for (auto& v : q) v /= length;
    return q;
}

std::vector<double> sampleChannel(const GlbAnimation::Channel& channel, double t) {
    const auto& times = channel.times;
    const int n = pathSize(channel.path);
    const auto at = [&](std::size_t k) {
        return std::vector<double>(channel.values.begin() + k * n, channel.values.begin() + (k + 1) * n);
    };
    const std::size_t last = times.size() - 1;
    if (t <= times[0]) return at(0);
    if (t >= times[last]) return at(last);
    std::size_t lo = 0, hi = last;
    while (lo < hi) {
        const std::size_t mid = (lo + hi + 1) >> 1;
        if (times[mid] <= t) {
            lo = mid;
        } else {
            hi = mid - 1;
        }
    }
    if (channel.step) return at(lo);
    const double f = (t - times[lo]) / (static_cast<double>(times[lo + 1]) - times[lo]);
    const auto a = at(lo);
    const auto b = at(lo + 1);
    if (channel.path == GlbAnimation::Path::Rotation) return slerp(a, b, f);
    std::vector<double> out(n);
    for (int i = 0; i < n; i++) out[i] = a[i] + (b[i] - a[i]) * f;
    return out;
}

Matrix localAt(const GlbAnimation& animation, int index, double t) {
    const auto& node = animation.nodes[index];
    if (node.matrix) return *node.matrix;
    auto translation = node.translation;
    auto rotation = node.rotation;
    auto scale = node.scale;
    for (const auto& channel : animation.channels) {
        if (channel.node != index) continue;
        const auto v = sampleChannel(channel, t);
        switch (channel.path) {
            case GlbAnimation::Path::Translation:
                translation = {v[0], v[1], v[2]};
                break;
            case GlbAnimation::Path::Rotation:
                rotation = {v[0], v[1], v[2], v[3]};
                break;
            case GlbAnimation::Path::Scale:
                scale = {v[0], v[1], v[2]};
                break;
        }
    }
    return trsMatrix(translation, rotation, scale);
}

} // namespace

GlbModel parseGlb(std::string_view bytes, bool animated) {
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
    if (animated) model.animation = readAnimation(json, reader);
    const auto& animation = model.animation;
    constexpr double inf = std::numeric_limits<double>::infinity();
    std::array<double, 3> min{inf, inf, inf}, max{-inf, -inf, -inf};
    const auto& nodes = json["nodes"];

    // Rest pose: an animated node as its clip has it at t = 0.
    const auto restMatrix = [&](int index) {
        return animation && animation->joints.contains(index) ? localAt(*animation, index, 0)
                                                              : nodeMatrix(nodes[index]);
    };
    const auto imageOf = [&](const JSValue& material) -> std::optional<GlbImage> {
        if (!material.HasMember("pbrMetallicRoughness")) return {};
        const auto& pbr = material["pbrMetallicRoughness"];
        if (!pbr.HasMember("baseColorTexture") || !json.HasMember("textures") || !json.HasMember("images")) return {};
        const int texture = pbr["baseColorTexture"]["index"].GetInt();
        const auto& textures = json["textures"];
        if (texture < 0 || static_cast<rapidjson::SizeType>(texture) >= textures.Size() ||
            !textures[texture].HasMember("source")) {
            return {};
        }
        const auto& image = json["images"][textures[texture]["source"].GetInt()];
        if (!image.HasMember("bufferView")) return {};
        const auto& view = json["bufferViews"][image["bufferView"].GetInt()];
        const std::size_t start = view.HasMember("byteOffset") ? view["byteOffset"].GetUint() : 0;
        const std::size_t length = view["byteLength"].GetUint();
        if (start + length > bin.size()) throw std::runtime_error("GLB image overruns its buffer");
        return GlbImage{.bytes = std::string(bin.substr(start, length)),
                        .mimeType = image.HasMember("mimeType") ? image["mimeType"].GetString() : ""};
    };

    // Every mesh arrives in the model's own space, or, under a moving node (`joint`), in that node's space. `world` is
    // always the rest pose, which the bounds are taken from.
    const auto visit = [&](auto& self, int index, const Matrix& parent, const Matrix& parentRelative, int parentJoint)
        -> void {
        const auto& node = nodes[index];
        const Matrix local = restMatrix(index);
        const Matrix world = multiply(parent, local);
        const bool moves = animation && animation->joints.contains(index);
        const int joint = moves ? index : parentJoint;
        const Matrix relative = moves ? identity() : joint < 0 ? world : multiply(parentRelative, local);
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
                        const auto p = transformPoint(relative, x, y, z);
                        const auto rest = joint < 0 ? p : transformPoint(world, x, y, z);
                        for (int c = 0; c < 3; c++) {
                            out.position[i * 3 + c] = static_cast<float>(p[c]);
                            min[c] = std::min(min[c], rest[c]);
                            max[c] = std::max(max[c], rest[c]);
                        }
                        if (rawNormal.size() >= (i + 1) * 3) {
                            const double nx = rawNormal[i * 3], ny = rawNormal[i * 3 + 1], nz = rawNormal[i * 3 + 2];
                            std::array<double, 3> n{relative[0] * nx + relative[4] * ny + relative[8] * nz,
                                                    relative[1] * nx + relative[5] * ny + relative[9] * nz,
                                                    relative[2] * nx + relative[6] * ny + relative[10] * nz};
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
                    if (attributes.HasMember("TEXCOORD_0")) out.uv = reader.floats(attributes["TEXCOORD_0"].GetInt());
                    if (attributes.HasMember("_FLOODLIGHT")) {
                        auto flood = reader.floats(attributes["_FLOODLIGHT"].GetInt());
                        if (flood.size() == count) out.floodlight = std::move(flood);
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
                        if (material.HasMember("alphaMode") && material["alphaMode"].IsString()) {
                            out.alphaMode = material["alphaMode"].GetString();
                        }
                        if (material.HasMember("alphaCutoff") && material["alphaCutoff"].IsNumber()) {
                            out.alphaCutoff = material["alphaCutoff"].GetFloat();
                        }
                        if (material.HasMember("doubleSided") && material["doubleSided"].IsBool()) {
                            out.doubleSided = material["doubleSided"].GetBool();
                        }
                        out.image = imageOf(material);
                    }
                    out.node = joint;
                    model.primitives.push_back(std::move(out));
                }
            }
        }
        if (node.HasMember("children")) {
            for (const auto& child : node["children"].GetArray()) self(self, child.GetInt(), world, relative, joint);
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
    for (const int root : roots) visit(visit, root, identity(), identity(), -1);

    if (model.primitives.empty()) throw std::runtime_error("GLB has no primitives");
    for (int c = 0; c < 3; c++) {
        model.min[c] = static_cast<float>(min[c]);
        model.max[c] = static_cast<float>(max[c]);
    }
    return model;
}

std::map<int, std::array<float, 16>> poseGlb(const GlbAnimation& animation, double seconds) {
    const double d = animation.duration;
    const double t = d > 0 ? std::fmod(std::fmod(seconds, d) + d, d) : 0;
    std::map<int, Matrix> world;
    const auto worldOf = [&](auto& self, int index) -> Matrix {
        if (const auto it = world.find(index); it != world.end()) return it->second;
        const auto& node = animation.nodes[index];
        const Matrix local = localAt(animation, index, t);
        const Matrix m = node.parent < 0 ? local : multiply(self(self, node.parent), local);
        world.emplace(index, m);
        return m;
    };
    std::map<int, std::array<float, 16>> pose;
    for (const int joint : animation.joints) {
        const auto m = worldOf(worldOf, joint);
        std::array<float, 16> out{};
        for (int i = 0; i < 16; i++) out[i] = static_cast<float>(m[i]);
        pose.emplace(joint, out);
    }
    return pose;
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
