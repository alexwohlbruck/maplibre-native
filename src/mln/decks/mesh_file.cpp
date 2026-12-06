#include <mln/decks/mesh_file.hpp>

#include <mln/util/rapidjson.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace mln {
namespace decks {

namespace {

constexpr uint32_t magic = 0x314d5242; // "BRM1"
constexpr std::size_t maxBytes = 64u * 1024 * 1024;
constexpr uint32_t maxHeader = 8u * 1024 * 1024;
constexpr double maxSafeInteger = 9007199254740991.0;

/// Streams in file order: position, normal, colour, low colour, bias, spread, ground, lift. Version 1 has no lift.
constexpr std::size_t streamCount = 8;

enum class Element : uint8_t {
    Int32,
    Int8,
    Uint8,
    Float32,
    Uint32
};

/// How version 3 stores a stream: its element, the stride of a difference-coded stream, and whether its integers are
/// multiples of the header's quantum.
struct Layout {
    Element element;
    uint8_t delta;
    bool quantum;
};

constexpr std::array<Layout, streamCount + 1> compactLayouts{{
    {.element = Element::Int32, .delta = 3, .quantum = true},
    {.element = Element::Int8, .delta = 0, .quantum = false},
    {.element = Element::Uint8, .delta = 0, .quantum = false},
    {.element = Element::Uint8, .delta = 0, .quantum = false},
    {.element = Element::Float32, .delta = 0, .quantum = false},
    {.element = Element::Float32, .delta = 0, .quantum = false},
    {.element = Element::Int32, .delta = 1, .quantum = true},
    {.element = Element::Int32, .delta = 1, .quantum = true},
    {.element = Element::Int32, .delta = 1, .quantum = false},
}};

std::size_t elementBytes(Element element) {
    return element == Element::Int8 || element == Element::Uint8 ? 1 : 4;
}

constexpr std::size_t align4(std::size_t n) {
    return (n + 3) / 4 * 4;
}

[[noreturn]] void fail(const char* what) {
    throw std::runtime_error(what);
}

template <class T>
T readAt(const uint8_t* bytes, std::size_t i) {
    T value;
    std::memcpy(&value, bytes + i * sizeof(T), sizeof(T));
    return value;
}

bool isSafeCount(const JSValue& value) {
    if (value.IsUint64()) return value.GetUint64() <= static_cast<uint64_t>(maxSafeInteger);
    if (!value.IsDouble()) return false;
    const double n = value.GetDouble();
    return n >= 0 && n <= maxSafeInteger && std::floor(n) == n;
}

uint64_t countOf(const JSValue& value) {
    return value.IsUint64() ? value.GetUint64() : static_cast<uint64_t>(value.GetDouble());
}

/// A non-negative integer index offset, as `Number.isInteger(n) && n >= 0` reads it.
std::optional<uint64_t> indexOffset(const JSValue* value) {
    if (!value || !value->IsNumber() || !isSafeCount(*value)) return std::nullopt;
    return countOf(*value);
}

const JSValue* member(const JSValue& object, const char* name) {
    if (!object.IsObject()) return nullptr;
    const auto it = object.FindMember(name);
    return it == object.MemberEnd() ? nullptr : &it->value;
}

// Surfaces: what objects and routes read, not what is drawn.

[[noreturn]] void invalidMetadata() {
    fail("Invalid bridge mesh metadata");
}

double number(const JSValue* value) {
    if (!value || !value->IsNumber()) invalidMetadata();
    return value->GetDouble();
}

template <class T, class Read>
std::vector<T> listOf(const JSValue* value, Read read) {
    if (!value || !value->IsArray()) invalidMetadata();
    std::vector<T> out;
    out.reserve(value->Size());
    for (const auto& item : value->GetArray()) out.push_back(read(item));
    return out;
}

template <class Read>
auto required(const JSValue* value, Read read) {
    if (!value) invalidMetadata();
    return read(*value);
}

template <class T, class Read>
std::optional<T> optional(const JSValue* value, Read read) {
    if (!value || value->IsNull()) return std::nullopt;
    return read(*value);
}

std::vector<double> numbers(const JSValue* value) {
    return listOf<double>(value, [](const JSValue& v) { return number(&v); });
}

template <std::size_t N>
std::array<double, N> fixedNumbers(const JSValue* value) {
    if (!value || !value->IsArray() || value->Size() != N) invalidMetadata();
    std::array<double, N> out{};
    for (std::size_t i = 0; i < N; i++) out[i] = number(&(*value)[static_cast<rapidjson::SizeType>(i)]);
    return out;
}

Point point(const JSValue& value) {
    return fixedNumbers<2>(&value);
}

std::vector<Point> points(const JSValue* value) {
    return listOf<Point>(value, point);
}

Bounds bounds(const JSValue& value) {
    return {.minX = number(member(value, "minX")),
            .minY = number(member(value, "minY")),
            .maxX = number(member(value, "maxX")),
            .maxY = number(member(value, "maxY"))};
}

WayKind kind(const JSValue& value) {
    if (!value.IsString()) invalidMetadata();
    const std::string_view name{value.GetString(), value.GetStringLength()};
    if (name == "road") return WayKind::Road;
    if (name == "rail") return WayKind::Rail;
    if (name == "path") return WayKind::Path;
    invalidMetadata();
}

bool flag(const JSValue* value) {
    return value && value->IsBool() && value->GetBool();
}

Chain chain(const JSValue& value) {
    const JSValue* grounded = member(value, "grounded");
    if (!grounded || !grounded->IsArray() || grounded->Size() != 2 || !(*grounded)[0].IsBool() ||
        !(*grounded)[1].IsBool()) {
        invalidMetadata();
    }
    const JSValue* road = member(value, "road");
    return {.points = points(member(value, "points")),
            .layer = static_cast<int32_t>(number(member(value, "layer"))),
            .width = number(member(value, "width")),
            .kind = required(member(value, "kind"), kind),
            .zoom = optional<double>(member(value, "zoom"), [](const JSValue& v) { return number(&v); }),
            .tile = optional<Bounds>(member(value, "tile"), bounds),
            .road = road && road->IsString() ? std::optional<std::string>(road->GetString()) : std::nullopt,
            .grounded = {(*grounded)[0].GetBool(), (*grounded)[1].GetBool()},
            .edges = fixedNumbers<2>(member(value, "edges")),
            .sides = optional<std::array<std::vector<double>, 2>>(member(value, "sides"),
                                                                  [](const JSValue& v) {
                                                                      if (!v.IsArray() || v.Size() != 2)
                                                                          invalidMetadata();
                                                                      return std::array<std::vector<double>, 2>{
                                                                          numbers(&v[0]), numbers(&v[1])};
                                                                  }),
            .caps = optional<std::array<double, 4>>(member(value, "caps"),
                                                    [](const JSValue& v) { return fixedNumbers<4>(&v); })};
}

DeckSurface surface(const JSValue& value) {
    const auto optionalNumbers = [&](const char* name) {
        return optional<std::vector<double>>(member(value, name), [](const JSValue& v) { return numbers(&v); });
    };
    return {.points = points(member(value, "points")),
            .z = numbers(member(value, "z")),
            .d = numbers(member(value, "d")),
            .width = number(member(value, "width")),
            .bounds = optional<Bounds>(member(value, "bounds"), bounds),
            .bias = optionalNumbers("bias"),
            .low = optionalNumbers("low"),
            .ground = optionalNumbers("ground"),
            .lift = optionalNumbers("lift"),
            .kind = optional<WayKind>(member(value, "kind"), kind),
            .edges = optional<std::array<std::vector<Point>, 2>>(member(value, "edges"),
                                                                 [](const JSValue& v) {
                                                                     if (!v.IsArray() || v.Size() != 2) {
                                                                         invalidMetadata();
                                                                     }
                                                                     return std::array<std::vector<Point>, 2>{
                                                                         points(&v[0]), points(&v[1])};
                                                                 }),
            .tops = optional<std::vector<Top>>(member(value, "tops"),
                                               [](const JSValue& v) {
                                                   return listOf<Top>(&v, [](const JSValue& top) {
                                                       if (!top.IsArray() || top.Size() != 4) invalidMetadata();
                                                       Top out{};
                                                       for (rapidjson::SizeType i = 0; i < 4; i++) {
                                                           out[i] = fixedNumbers<3>(&top[i]);
                                                       }
                                                       return out;
                                                   });
                                               }),
            .sidewalks = flag(member(value, "sidewalks")),
            .roofed = flag(member(value, "roofed"))};
}

UnderWay underWay(const JSValue& value) {
    return {.points = points(member(value, "points")),
            .half = number(member(value, "half")),
            .bounds = required(member(value, "bounds"), bounds)};
}

std::vector<UnderWay> underWays(const JSValue* value) {
    return value ? listOf<UnderWay>(value, underWay) : std::vector<UnderWay>{};
}

// Streams.

/// A stream's values as doubles, version 3's integers summed and scaled back.
std::vector<double> expand(const uint8_t* bytes, std::size_t n, const Layout& layout, double quantum) {
    std::vector<double> out(n);
    const double factor = layout.quantum ? quantum : 1.0;
    std::array<int64_t, 3> sums{};
    for (std::size_t i = 0; i < n; i++) {
        double raw = 0;
        switch (layout.element) {
            case Element::Int32:
                raw = readAt<int32_t>(bytes, i);
                break;
            case Element::Int8:
                raw = readAt<int8_t>(bytes, i);
                break;
            case Element::Uint8:
                raw = readAt<uint8_t>(bytes, i);
                break;
            case Element::Float32:
                raw = readAt<float>(bytes, i);
                break;
            case Element::Uint32:
                raw = readAt<uint32_t>(bytes, i);
                break;
        }
        if (layout.delta) {
            auto& sum = sums[i % layout.delta];
            sum += static_cast<int64_t>(raw);
            raw = static_cast<double>(sum);
        }
        out[i] = raw * factor;
    }
    return out;
}

int8_t normalByte(double value) {
    return static_cast<int8_t>(std::lround(std::clamp(value, -1.0, 1.0) * 127.0));
}

uint8_t slotByte(double value) {
    return static_cast<uint8_t>(std::lround(std::clamp(value, 0.0, 255.0)));
}

} // namespace

bool isMeshFile(std::string_view name) {
    constexpr std::string_view suffix = ".brm";
    if (name.size() != 64 + suffix.size() || !name.ends_with(suffix)) return false;
    return std::all_of(
        name.begin(), name.begin() + 64, [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

DeckMesh decodeMesh(std::span<const uint8_t> buffer) {
    if (buffer.size() < 12 || buffer.size() > maxBytes) fail("Invalid bridge mesh size");
    const uint8_t* bytes = buffer.data();
    if (readAt<uint32_t>(bytes, 0) != magic) fail("Unsupported bridge mesh");
    const uint32_t length = readAt<uint32_t>(bytes, 1);
    const uint32_t start = readAt<uint32_t>(bytes, 2);
    if (length > maxHeader || start != 12 + align4(length) || start > buffer.size()) {
        fail("Invalid bridge mesh header");
    }

    JSDocument header;
    header.Parse<rapidjson::kParseFullPrecisionFlag>(reinterpret_cast<const char*>(bytes + 12), length);
    if (header.HasParseError() || !header.IsObject()) invalidMetadata();

    const JSValue* versionValue = member(header, "version");
    const uint32_t version = versionValue && versionValue->IsUint() ? versionValue->GetUint() : 0;
    const std::size_t streams = version == 1 ? streamCount - 1 : streamCount;
    const bool compact = version == 3;
    const JSValue* lengthsValue = member(header, "lengths");
    const JSValue* quantumValue = member(header, "quantum");
    const JSValue* originValue = member(header, "origin");
    const JSValue* standsValue = member(header, "stands");
    if (version < 1 || version > 3 || !lengthsValue || !lengthsValue->IsArray() ||
        lengthsValue->Size() != streams + 1 ||
        !std::all_of(lengthsValue->Begin(), lengthsValue->End(), [](const JSValue& n) { return isSafeCount(n); }) ||
        (compact && !(quantumValue && quantumValue->IsNumber() && quantumValue->GetDouble() > 0)) || !originValue ||
        !originValue->IsArray() || originValue->Size() != 2 ||
        !std::all_of(originValue->Begin(),
                     originValue->End(),
                     [](const JSValue& n) { return n.IsNumber() && std::isfinite(n.GetDouble()); }) ||
        !standsValue || !standsValue->IsArray()) {
        invalidMetadata();
    }

    std::vector<uint64_t> lengths;
    for (const auto& n : lengthsValue->GetArray()) lengths.push_back(countOf(n));
    const double quantum = compact ? quantumValue->GetDouble() : 1.0;
    const auto layoutOf = [&](std::size_t i) -> Layout {
        if (compact) return compactLayouts[i == streams ? streamCount : i];
        return {.element = i == streams ? Element::Uint32 : Element::Float32, .delta = 0, .quantum = false};
    };

    const uint64_t count = lengths[0] / 3;
    const uint64_t indexCount = lengths[streams];
    uint64_t end = start;
    for (std::size_t i = 0; i <= streams; i++) {
        end = end + lengths[i] * elementBytes(layoutOf(i).element);
        if (compact) end = align4(end);
        if (end > maxBytes) fail("Invalid bridge mesh streams");
    }
    const JSValue* rangesValue = member(header, "ranges");
    const auto paintFrom = indexOffset(rangesValue ? member(*rangesValue, "paintFrom") : nullptr);
    const auto railsFrom = indexOffset(rangesValue ? member(*rangesValue, "railsFrom") : nullptr);
    const auto routesFrom = indexOffset(rangesValue ? member(*rangesValue, "routesFrom") : nullptr);
    const auto validOffset = [&](const std::optional<uint64_t>& n) {
        return n && *n <= indexCount && *n % 3 == 0;
    };
    if (lengths[0] % 3 || indexCount % 3 || lengths[1] != count * 3 || lengths[2] != count * 3 ||
        lengths[3] != count * 3 || lengths[4] != count || lengths[5] != count * 3 || !validOffset(paintFrom) ||
        !validOffset(railsFrom) || !validOffset(routesFrom) || *paintFrom > *railsFrom || *railsFrom > *routesFrom ||
        lengths[6] != count || (streams > 7 && lengths[7] != count) || end != buffer.size()) {
        fail("Invalid bridge mesh streams");
    }

    std::size_t offset = start;
    std::array<std::vector<double>, streamCount> values;
    for (std::size_t i = 0; i < streams; i++) {
        const Layout layout = layoutOf(i);
        values[i] = expand(bytes + offset, lengths[i], layout, quantum);
        offset += lengths[i] * elementBytes(layout.element);
        if (compact) offset = align4(offset);
    }

    DeckMesh mesh{.version = version,
                  .origin = {(*originValue)[0].GetDouble(), (*originValue)[1].GetDouble()},
                  .ranges = {.paintFrom = static_cast<uint32_t>(*paintFrom),
                             .railsFrom = static_cast<uint32_t>(*railsFrom),
                             .routesFrom = static_cast<uint32_t>(*routesFrom)},
                  .lifted = streams == streamCount,
                  .vertices = {},
                  .indices = {},
                  .stands = {},
                  .under = {},
                  .tracks = {}};

    const uint8_t* indexBytes = bytes + offset;
    mesh.indices.resize(indexCount);
    int64_t at = 0;
    for (std::size_t i = 0; i < indexCount; i++) {
        if (compact) {
            at += readAt<int32_t>(indexBytes, i);
            mesh.indices[i] = static_cast<uint32_t>(at);
        } else {
            mesh.indices[i] = readAt<uint32_t>(indexBytes, i);
        }
        if (mesh.indices[i] >= count) fail("Invalid bridge mesh indices");
    }

    const auto& [position, normal, color, low, bias, spread, ground, lift] = values;
    mesh.vertices.resize(count);
    for (std::size_t v = 0; v < count; v++) {
        auto& vertex = mesh.vertices[v];
        for (std::size_t k = 0; k < 3; k++) {
            vertex.position[k] = static_cast<float>(position[v * 3 + k]);
            vertex.normal[k] = compact ? static_cast<int8_t>(normal[v * 3 + k]) : normalByte(normal[v * 3 + k]);
            vertex.spread[k] = static_cast<float>(spread[v * 3 + k]);
        }
        vertex.normal[3] = 0;
        vertex.slots = {slotByte(color[v * 3]), slotByte(low[v * 3]), 0, 0};
        vertex.bias = static_cast<float>(bias[v]);
        vertex.lift = mesh.lifted ? static_cast<float>(lift[v]) : 0.0f;
    }

    mesh.stands = listOf<Stand>(standsValue, [](const JSValue& stand) {
        return Stand{.chain = required(member(stand, "chain"), chain),
                     .surface = required(member(stand, "surface"), surface)};
    });
    mesh.under = underWays(member(header, "under"));
    mesh.tracks = underWays(member(header, "tracks"));
    return mesh;
}

std::size_t gpuBytes(const DeckMesh& mesh) {
    return mesh.vertices.size() * sizeof(DeckVertex) + mesh.indices.size() * sizeof(uint32_t);
}

} // namespace decks
} // namespace mln
