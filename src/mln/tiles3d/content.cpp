#include <mln/tiles3d/content.hpp>

#include <draco/compression/decode.h>
#include <rapidjson/document.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <stdexcept>

namespace mln {
namespace tiles3d {

namespace {

constexpr uint32_t glbMagic = 0x46546C67;
constexpr uint32_t jsonChunk = 0x4E4F534A;
constexpr uint32_t binChunk = 0x004E4942;
constexpr std::size_t maxVerticesPerPart = 65535;

using Json = rapidjson::Value;

uint32_t u32(std::string_view bytes, std::size_t at) {
    uint32_t v;
    std::memcpy(&v, bytes.data() + at, 4);
    return v;
}

struct Glb {
    rapidjson::Document json;
    std::string_view bin;

    const Json& array(const char* name) const {
        static const Json empty(rapidjson::kArrayType);
        return json.HasMember(name) && json[name].IsArray() ? json[name] : empty;
    }

    std::string_view view(int index) const {
        const auto& views = array("bufferViews");
        if (index < 0 || static_cast<rapidjson::SizeType>(index) >= views.Size()) throw std::runtime_error("bad bufferView");
        const auto& v = views[index];
        if (v.HasMember("buffer") && v["buffer"].GetInt() != 0) throw std::runtime_error("external glTF buffer");
        const std::size_t offset = v.HasMember("byteOffset") ? v["byteOffset"].GetUint64() : 0;
        const std::size_t length = v["byteLength"].GetUint64();
        if (offset + length > bin.size()) throw std::runtime_error("bufferView past the binary chunk");
        return bin.substr(offset, length);
    }
};

Glb readGlb(std::string_view bytes) {
    if (bytes.size() < 20 || u32(bytes, 0) != glbMagic || u32(bytes, 4) != 2) throw std::runtime_error("not a glTF 2 binary");
    Glb glb;
    std::size_t at = 12;
    while (at + 8 <= bytes.size()) {
        const uint32_t length = u32(bytes, at);
        const uint32_t type = u32(bytes, at + 4);
        if (at + 8 + length > bytes.size()) throw std::runtime_error("truncated glTF chunk");
        const auto chunk = bytes.substr(at + 8, length);
        if (type == jsonChunk) {
            glb.json.Parse(chunk.data(), chunk.size());
            if (glb.json.HasParseError() || !glb.json.IsObject()) throw std::runtime_error("bad glTF JSON");
        } else if (type == binChunk) {
            glb.bin = chunk;
        }
        at += 8 + ((length + 3) & ~3u);
    }
    if (!glb.json.IsObject()) throw std::runtime_error("glTF without JSON");
    return glb;
}

int components(std::string_view type) {
    if (type == "SCALAR") return 1;
    if (type == "VEC2") return 2;
    if (type == "VEC3") return 3;
    if (type == "VEC4") return 4;
    throw std::runtime_error("unsupported accessor type");
}

double readComponent(const char* p, int componentType, bool normalized) {
    switch (componentType) {
        case 5126: {
            float f;
            std::memcpy(&f, p, 4);
            return f;
        }
        case 5121: {
            const double v = *reinterpret_cast<const uint8_t*>(p);
            return normalized ? v / 255 : v;
        }
        case 5120: {
            const double v = *reinterpret_cast<const int8_t*>(p);
            return normalized ? std::max(v / 127, -1.0) : v;
        }
        case 5123: {
            uint16_t v;
            std::memcpy(&v, p, 2);
            return normalized ? v / 65535.0 : v;
        }
        case 5122: {
            int16_t v;
            std::memcpy(&v, p, 2);
            return normalized ? std::max(v / 32767.0, -1.0) : v;
        }
        case 5125: {
            uint32_t v;
            std::memcpy(&v, p, 4);
            return v;
        }
    }
    throw std::runtime_error("unsupported component type");
}

int componentSize(int componentType) {
    switch (componentType) {
        case 5120:
        case 5121:
            return 1;
        case 5122:
        case 5123:
            return 2;
        default:
            return 4;
    }
}

/// An accessor's values, `want` components per element.
std::vector<double> readAccessor(const Glb& glb, int index, int want) {
    const auto& accessors = glb.array("accessors");
    if (index < 0 || static_cast<rapidjson::SizeType>(index) >= accessors.Size()) throw std::runtime_error("bad accessor");
    const auto& a = accessors[index];
    if (a.HasMember("sparse")) throw std::runtime_error("sparse accessors are not supported");
    const int type = a["componentType"].GetInt();
    const int n = components(a["type"].GetString());
    const std::size_t count = a["count"].GetUint64();
    const bool normalized = a.HasMember("normalized") && a["normalized"].GetBool();
    std::vector<double> out(count * want, 0);
    if (!a.HasMember("bufferView")) return out;
    const auto view = glb.view(a["bufferView"].GetInt());
    const auto& viewJson = glb.array("bufferViews")[a["bufferView"].GetInt()];
    const std::size_t offset = a.HasMember("byteOffset") ? a["byteOffset"].GetUint64() : 0;
    const std::size_t size = componentSize(type);
    const std::size_t stride = viewJson.HasMember("byteStride") ? viewJson["byteStride"].GetUint64() : size * n;
    if (count > 0 && offset + stride * (count - 1) + size * n > view.size()) throw std::runtime_error("accessor past its view");
    for (std::size_t i = 0; i < count; i++) {
        for (int c = 0; c < std::min(n, want); c++) {
            out[i * want + c] = readComponent(view.data() + offset + stride * i + size * c, type, normalized);
        }
    }
    return out;
}

Mat4 nodeMatrix(const Json& node) {
    if (node.HasMember("matrix") && node["matrix"].IsArray() && node["matrix"].Size() == 16) {
        Mat4 m{};
        for (rapidjson::SizeType i = 0; i < 16; i++) m[i] = node["matrix"][i].GetDouble();
        return m;
    }
    Mat4 m = identity();
    if (node.HasMember("scale")) {
        const auto& s = node["scale"];
        m = multiply({s[0].GetDouble(), 0, 0, 0, 0, s[1].GetDouble(), 0, 0, 0, 0, s[2].GetDouble(), 0, 0, 0, 0, 1}, m);
    }
    if (node.HasMember("rotation")) {
        const auto& r = node["rotation"];
        const double x = r[0].GetDouble(), y = r[1].GetDouble(), z = r[2].GetDouble(), w = r[3].GetDouble();
        const Mat4 rot{1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0,
                       2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0,
                       2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0,
                       0, 0, 0, 1};
        m = multiply(rot, m);
    }
    if (node.HasMember("translation")) {
        const auto& t = node["translation"];
        m = multiply({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, t[0].GetDouble(), t[1].GetDouble(), t[2].GetDouble(), 1}, m);
    }
    return m;
}

struct Primitive {
    std::vector<double> position; // xyz
    std::vector<double> uv;       // uv, empty without
    std::vector<uint32_t> index;
};

Primitive readDraco(const Glb& glb, const Json& draco) {
    const auto view = glb.view(draco["bufferView"].GetInt());
    draco::DecoderBuffer buffer;
    buffer.Init(view.data(), view.size());
    draco::Decoder decoder;
    auto decoded = decoder.DecodeMeshFromBuffer(&buffer);
    if (!decoded.ok()) throw std::runtime_error(std::string("Draco: ") + decoded.status().error_msg());
    const std::unique_ptr<draco::Mesh> mesh = std::move(decoded).value();
    const auto& attributes = draco["attributes"];
    const auto read = [&](const char* name, int n) {
        std::vector<double> out;
        if (!attributes.HasMember(name)) return out;
        const auto* attribute = mesh->GetAttributeByUniqueId(attributes[name].GetUint());
        if (!attribute) return out;
        out.resize(static_cast<std::size_t>(mesh->num_points()) * n);
        std::array<float, 4> value{};
        for (draco::PointIndex i(0); i < mesh->num_points(); ++i) {
            attribute->ConvertValue<float>(attribute->mapped_index(i), static_cast<int8_t>(n), value.data());
            for (int c = 0; c < n; c++) out[i.value() * n + c] = value[c];
        }
        return out;
    };
    Primitive p;
    p.position = read("POSITION", 3);
    p.uv = read("TEXCOORD_0", 2);
    p.index.reserve(static_cast<std::size_t>(mesh->num_faces()) * 3);
    for (draco::FaceIndex f(0); f < mesh->num_faces(); ++f) {
        const auto& face = mesh->face(f);
        for (int k = 0; k < 3; k++) p.index.push_back(face[k].value());
    }
    return p;
}

Primitive readPrimitive(const Glb& glb, const Json& primitive) {
    if (primitive.HasMember("extensions") && primitive["extensions"].HasMember("KHR_draco_mesh_compression")) {
        return readDraco(glb, primitive["extensions"]["KHR_draco_mesh_compression"]);
    }
    const auto& attributes = primitive["attributes"];
    Primitive p;
    p.position = readAccessor(glb, attributes["POSITION"].GetInt(), 3);
    if (attributes.HasMember("TEXCOORD_0")) p.uv = readAccessor(glb, attributes["TEXCOORD_0"].GetInt(), 2);
    if (primitive.HasMember("indices")) {
        for (const double i : readAccessor(glb, primitive["indices"].GetInt(), 1)) p.index.push_back(static_cast<uint32_t>(i));
    } else {
        p.index.resize(p.position.size() / 3);
        for (uint32_t i = 0; i < p.index.size(); i++) p.index[i] = i;
    }
    return p;
}

/// Cuts a primitive into parts whose vertices a 16-bit index reaches.
void addParts(MeshContent& content,
              std::vector<MeshVertex>&& vertices,
              const std::vector<uint32_t>& index,
              int image,
              const std::array<float, 4>& color) {
    if (vertices.size() <= maxVerticesPerPart) {
        MeshContent::Part part{.vertices = std::move(vertices), .indices = {}, .image = image, .color = color};
        part.indices.assign(index.begin(), index.end());
        content.parts.push_back(std::move(part));
        return;
    }
    std::vector<int32_t> remap(vertices.size(), -1);
    MeshContent::Part part{.vertices = {}, .indices = {}, .image = image, .color = color};
    const auto flush = [&] {
        std::fill(remap.begin(), remap.end(), -1);
        content.parts.push_back(std::move(part));
        part = MeshContent::Part{.vertices = {}, .indices = {}, .image = image, .color = color};
    };
    for (std::size_t t = 0; t + 2 < index.size(); t += 3) {
        if (part.vertices.size() + 3 > maxVerticesPerPart) flush();
        for (int k = 0; k < 3; k++) {
            auto& slot = remap[index[t + k]];
            if (slot < 0) {
                slot = static_cast<int32_t>(part.vertices.size());
                part.vertices.push_back(vertices[index[t + k]]);
            }
            part.indices.push_back(static_cast<uint16_t>(slot));
        }
    }
    if (!part.indices.empty()) content.parts.push_back(std::move(part));
}

void buildGround(MeshContent& content) {
    auto& grid = content.ground;
    double minE = std::numeric_limits<double>::max(), minS = minE, maxE = -minE, maxS = -minE;
    for (const auto& part : content.parts) {
        for (const auto& v : part.vertices) {
            minE = std::min<double>(minE, v.position[0]);
            maxE = std::max<double>(maxE, v.position[0]);
            minS = std::min<double>(minS, v.position[1]);
            maxS = std::max<double>(maxS, v.position[1]);
        }
    }
    constexpr int n = HeightGrid::size;
    grid.heights.assign(n * n, std::numeric_limits<float>::quiet_NaN());
    if (minE > maxE) return;
    grid.west = content.x + minE * content.perMetre;
    grid.east = content.x + maxE * content.perMetre;
    grid.north = content.y + minS * content.perMetre;
    grid.south = content.y + maxS * content.perMetre;
    const double cellE = std::max(1e-6, (maxE - minE) / n), cellS = std::max(1e-6, (maxS - minS) / n);
    for (const auto& part : content.parts) {
        for (std::size_t t = 0; t + 2 < part.indices.size(); t += 3) {
            const auto& a = part.vertices[part.indices[t]].position;
            const auto& b = part.vertices[part.indices[t + 1]].position;
            const auto& c = part.vertices[part.indices[t + 2]].position;
            const double det = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1]);
            if (std::abs(det) < 1e-9) continue;
            const auto cells = [&](double lo, double hi, double origin, double cell) {
                return std::pair{std::max(0, static_cast<int>(std::ceil((lo - origin) / cell - 0.5))),
                                 std::min(n - 1, static_cast<int>(std::floor((hi - origin) / cell - 0.5)))};
            };
            const auto [i0, i1] = cells(std::min({a[0], b[0], c[0]}), std::max({a[0], b[0], c[0]}), minE, cellE);
            const auto [j0, j1] = cells(std::min({a[1], b[1], c[1]}), std::max({a[1], b[1], c[1]}), minS, cellS);
            for (int j = j0; j <= j1; j++) {
                const double py = minS + (j + 0.5) * cellS;
                for (int i = i0; i <= i1; i++) {
                    const double px = minE + (i + 0.5) * cellE;
                    const double l1 = ((b[1] - c[1]) * (px - c[0]) + (c[0] - b[0]) * (py - c[1])) / det;
                    const double l2 = ((c[1] - a[1]) * (px - c[0]) + (a[0] - c[0]) * (py - c[1])) / det;
                    const double l3 = 1 - l1 - l2;
                    if (l1 < -1e-6 || l2 < -1e-6 || l3 < -1e-6) continue;
                    const float h = static_cast<float>(l1 * a[2] + l2 * b[2] + l3 * c[2]);
                    auto& cell = grid.heights[j * n + i];
                    if (std::isnan(cell) || h > cell) cell = h;
                }
            }
        }
    }
}

} // namespace

std::optional<double> HeightGrid::at(double x, double y) const {
    if (heights.empty() || x < west || x > east || y < north || y > south || east <= west || south <= north) {
        return std::nullopt;
    }
    const int i = std::clamp(static_cast<int>((x - west) / (east - west) * size), 0, size - 1);
    const int j = std::clamp(static_cast<int>((y - north) / (south - north) * size), 0, size - 1);
    const float h = heights[j * size + i];
    if (std::isnan(h)) return std::nullopt;
    return h;
}

std::vector<std::string> splitCredits(std::string_view copyright) {
    std::vector<std::string> out;
    while (!copyright.empty()) {
        const auto semi = copyright.find(';');
        auto part = copyright.substr(0, semi);
        while (!part.empty() && std::isspace(static_cast<unsigned char>(part.front()))) part.remove_prefix(1);
        while (!part.empty() && std::isspace(static_cast<unsigned char>(part.back()))) part.remove_suffix(1);
        if (!part.empty()) out.emplace_back(part);
        if (semi == std::string_view::npos) break;
        copyright.remove_prefix(semi + 1);
    }
    return out;
}

std::shared_ptr<MeshContent> parseGlbContent(std::string_view bytes, const Mat4& transform, const Geodetic& anchor) {
    const auto glb = readGlb(bytes);
    auto content = std::make_shared<MeshContent>();
    const auto [ax, ay] = mercator(anchor.lng, anchor.lat);
    content->x = ax;
    content->y = ay;
    content->perMetre = perMetreAt(anchor.lat);

    const auto& json = glb.json;
    if (json.HasMember("asset") && json["asset"].HasMember("copyright") && json["asset"]["copyright"].IsString()) {
        content->credits = splitCredits(json["asset"]["copyright"].GetString());
    }

    Mat4 base = transform;
    if (json.HasMember("extensions") && json["extensions"].HasMember("CESIUM_RTC")) {
        const auto& c = json["extensions"]["CESIUM_RTC"]["center"];
        base = multiply(base, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, c[0].GetDouble(), c[1].GetDouble(), c[2].GetDouble(), 1});
    }
    base = multiply(base, yUpToZUp());

    std::map<int, int> imageSlots;
    const auto imageOf = [&](const Json& primitive) -> std::pair<int, std::array<float, 4>> {
        std::array<float, 4> color{1, 1, 1, 1};
        if (!primitive.HasMember("material")) return {-1, color};
        const auto& materials = glb.array("materials");
        const auto& material = materials[primitive["material"].GetInt()];
        if (!material.HasMember("pbrMetallicRoughness")) return {-1, color};
        const auto& pbr = material["pbrMetallicRoughness"];
        if (pbr.HasMember("baseColorFactor")) {
            for (rapidjson::SizeType i = 0; i < 4; i++) color[i] = pbr["baseColorFactor"][i].GetFloat();
        }
        if (!pbr.HasMember("baseColorTexture")) return {-1, color};
        const auto& texture = glb.array("textures")[pbr["baseColorTexture"]["index"].GetInt()];
        if (!texture.HasMember("source")) return {-1, color};
        const int source = texture["source"].GetInt();
        if (const auto found = imageSlots.find(source); found != imageSlots.end()) return {found->second, color};
        const auto& image = glb.array("images")[source];
        if (!image.HasMember("bufferView")) return {-1, color};
        auto decoded = std::make_shared<PremultipliedImage>(decodeImage(std::string(glb.view(image["bufferView"].GetInt()))));
        if (!decoded->valid()) return {-1, color};
        const int slot = static_cast<int>(content->images.size());
        content->bytes += decoded->bytes() * 4 / 3;
        content->images.push_back(std::move(decoded));
        imageSlots.emplace(source, slot);
        return {slot, color};
    };

    const auto& nodes = glb.array("nodes");
    const auto& meshes = glb.array("meshes");
    const auto visit = [&](auto&& self, int index, const Mat4& parent) -> void {
        const auto& node = nodes[index];
        const Mat4 m = multiply(parent, nodeMatrix(node));
        if (node.HasMember("mesh")) {
            for (const auto& primitive : meshes[node["mesh"].GetInt()]["primitives"].GetArray()) {
                if (primitive.HasMember("mode") && primitive["mode"].GetInt() != 4) continue;
                auto p = readPrimitive(glb, primitive);
                const std::size_t count = p.position.size() / 3;
                std::vector<MeshVertex> vertices(count);
                for (std::size_t i = 0; i < count; i++) {
                    const auto g = toGeodetic(transformPoint(m, {p.position[i * 3], p.position[i * 3 + 1], p.position[i * 3 + 2]}));
                    const auto [mx, my] = mercator(g.lng, g.lat);
                    vertices[i].position = {static_cast<float>((mx - ax) / content->perMetre),
                                            static_cast<float>((my - ay) / content->perMetre),
                                            static_cast<float>(g.height)};
                    vertices[i].uv = p.uv.empty() ? std::array<float, 2>{0, 0}
                                                  : std::array<float, 2>{static_cast<float>(p.uv[i * 2]),
                                                                         static_cast<float>(p.uv[i * 2 + 1])};
                }
                for (const auto i : p.index) {
                    if (i >= count) throw std::runtime_error("glTF index past its vertices");
                }
                const auto [image, color] = imageOf(primitive);
                addParts(*content, std::move(vertices), p.index, image, color);
            }
        }
        if (node.HasMember("children")) {
            for (const auto& child : node["children"].GetArray()) self(self, child.GetInt(), m);
        }
    };
    std::vector<int> roots;
    const auto& scenes = glb.array("scenes");
    if (!scenes.Empty()) {
        const int scene = json.HasMember("scene") ? json["scene"].GetInt() : 0;
        for (const auto& n : scenes[scene]["nodes"].GetArray()) roots.push_back(n.GetInt());
    } else {
        for (rapidjson::SizeType i = 0; i < nodes.Size(); i++) roots.push_back(static_cast<int>(i));
    }
    for (const int root : roots) visit(visit, root, base);

    for (const auto& part : content->parts) {
        content->bytes += part.vertices.size() * sizeof(MeshVertex) + part.indices.size() * sizeof(uint16_t);
    }
    buildGround(*content);
    return content;
}

} // namespace tiles3d
} // namespace mln
