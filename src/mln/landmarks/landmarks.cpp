#include <mln/landmarks/landmarks.hpp>

#include <mln/objects/vary.hpp>
#include <mln/tile/geometry_tile_data.hpp>
#include <mln/util/rapidjson.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <numbers>
#include <regex>
#include <set>
#include <sstream>

namespace mln {
namespace landmarks {

namespace {

constexpr double pi = std::numbers::pi;
constexpr double metresPerDegree = 111320;
constexpr double metresPerDegreeLat = 110574;
/// How far outside what the model covers a building may reach and still be inside it.
constexpr double footprintTolerance = 1.5;

RGB hex(std::string_view h) {
    RGB out{};
    for (int i = 0; i < 3; i++) {
        out[i] = static_cast<float>(std::strtol(std::string(h.substr(1 + i * 2, 2)).c_str(), nullptr, 16)) / 255.0f;
    }
    return out;
}

bool startsWith(std::string_view s, std::string_view prefix) {
    return s.substr(0, prefix.size()) == prefix;
}

struct SurfaceRole {
    std::string_view prefix;
    int role;
    RGB LandmarkSurfaces::*surface;
};

// `path-casing` is checked before `path`.
constexpr std::array<SurfaceRole, 5> surfaceRoles{{
    {"foliage", Foliage, &LandmarkSurfaces::foliage},
    {"bark", Bark, &LandmarkSurfaces::bark},
    {"grass", Grass, &LandmarkSurfaces::grass},
    {"path-casing", PathCasing, &LandmarkSurfaces::pathCasing},
    {"path", Path, &LandmarkSurfaces::path},
}};

const SurfaceRole* surfaceRole(std::string_view material) {
    for (const auto& role : surfaceRoles) {
        if (material == role.prefix ||
            (startsWith(material, role.prefix) && material.size() > role.prefix.size() &&
             material[role.prefix.size()] == '-')) {
            return &role;
        }
    }
    return nullptr;
}

/// JavaScript's `Number(value)`, or nullopt where that is not finite.
std::optional<double> number(const std::optional<Value>& value) {
    if (!value) return std::nullopt;
    return value->match(
        [](double v) -> std::optional<double> { return std::isfinite(v) ? std::optional(v) : std::nullopt; },
        [](int64_t v) -> std::optional<double> { return static_cast<double>(v); },
        [](uint64_t v) -> std::optional<double> { return static_cast<double>(v); },
        [](bool v) -> std::optional<double> { return v ? 1.0 : 0.0; },
        [](const std::string& s) -> std::optional<double> {
            const auto first = s.find_first_not_of(" \t\n\r");
            if (first == std::string::npos) return 0.0;
            const auto last = s.find_last_not_of(" \t\n\r");
            const std::string trimmed = s.substr(first, last - first + 1);
            char* end = nullptr;
            const double v = std::strtod(trimmed.c_str(), &end);
            if (end != trimmed.c_str() + trimmed.size() || !std::isfinite(v)) return std::nullopt;
            return v;
        },
        [](const NullValue&) -> std::optional<double> { return 0.0; },
        [](const auto&) -> std::optional<double> { return std::nullopt; });
}

std::optional<std::string> text(const std::optional<Value>& value) {
    if (!value) return std::nullopt;
    if (const auto* s = value->getString()) return *s;
    return std::nullopt;
}

std::vector<std::array<float, 3>> parseEntrances(const std::optional<std::string>& value) {
    std::vector<std::array<float, 3>> out;
    if (!value || value->empty()) return out;
    JSDocument json;
    json.Parse(value->c_str());
    if (json.HasParseError() || !json.IsArray()) return out;
    for (const auto& p : json.GetArray()) {
        if (out.size() >= maxEntrances) break;
        if (!p.IsArray() || p.Size() != 3) continue;
        bool usable = true;
        std::array<float, 3> point{};
        for (rapidjson::SizeType i = 0; i < 3; i++) {
            if (!p[i].IsNumber() || !std::isfinite(p[i].GetDouble())) {
                usable = false;
                break;
            }
            point[i] = static_cast<float>(p[i].GetDouble());
        }
        if (usable) out.push_back(point);
    }
    return out;
}

bool isOsmRef(std::string_view ref) {
    static const std::regex pattern("^(node|way|relation)/\\d+$");
    return std::regex_match(ref.begin(), ref.end(), pattern);
}

} // namespace

LandmarkSurfaces defaultSurfaces(bool dark) {
    if (dark) {
        return {.foliage = {0.123f, 0.177f, 0.1455f},
                .foliageAlt = {0.123f, 0.177f, 0.1455f},
                .bark = {0.0738f, 0.1062f, 0.0873f},
                .grass = {0.12336667f, 0.17522f, 0.1443f},
                .path = {0.2024f, 0.22264f, 0.2576f},
                .pathCasing = {0.0858f, 0.10354667f, 0.1342f}};
    }
    return {.foliage = {0.6328f, 0.7416f, 0.5784f},
            .foliageAlt = {0.6328f, 0.7416f, 0.5784f},
            .bark = {0.37968f, 0.44496f, 0.34704f},
            .grass = {0.77465f, 0.85036f, 0.68035f},
            .path = {0.924f, 0.91133333f, 0.886f},
            .pathCasing = {0.7592f, 0.72784f, 0.6808f}};
}

Flavor flavorOf(bool dark, const std::optional<LandmarkSurfaces>& surfaces) {
    Flavor flavor = dark ? Flavor{.palette = {{0.21f, 0.23933333f, 0.29f}},
                                  .harmony = {0.4f, 0.4f},
                                  .harmonyFloor = 0.35f,
                                  .harmonyNeutral = 0.8f,
                                  .lift = {0, 0},
                                  .tone = {0.75f, 0.7f},
                                  .glass = {0.14f, 0.18f, 0.27f},
                                  .glassMix = 0.3f,
                                  .windowLight = {0.95f, 0.76f, 0.5f},
                                  .windowGlow = 0.65f,
                                  .night = 1,
                                  .litScale = 1,
                                  .surfaces = {}}
                         : Flavor{.palette = {{0.8968f, 0.88448f, 0.8632f}},
                                  .harmony = {0.2f, 0.08f},
                                  .harmonyFloor = 0.78f,
                                  .harmonyNeutral = 0,
                                  .lift = {0.35f, 0.1f},
                                  .tone = {0, 0},
                                  .glass = {0.55f, 0.7f, 0.86f},
                                  .glassMix = 0.6f,
                                  .windowLight = {1, 0.82f, 0.56f},
                                  .windowGlow = 1,
                                  .night = 0,
                                  .litScale = 0,
                                  .surfaces = {}};
    flavor.surfaces = surfaces.value_or(defaultSurfaces(dark));
    return flavor;
}

const RGB& paletteFor(const Flavor& flavor, double seed) {
    const auto n = flavor.palette.size();
    return flavor.palette[std::min(n - 1, static_cast<std::size_t>(std::floor(seed * static_cast<double>(n))))];
}

double seedOf(std::string_view id) {
    uint32_t h = 2166136261u;
    for (const unsigned char c : id) h = (h ^ c) * 16777619u;
    return static_cast<double>(h) / 4294967296.0;
}

bool isWindow(std::string_view m) {
    return startsWith(m, "window");
}
bool isLamp(std::string_view m) {
    return startsWith(m, "lamp");
}
bool isNeon(std::string_view m) {
    return startsWith(m, "neon");
}
bool isWire(std::string_view m) {
    return startsWith(m, "wire");
}
bool isFineWire(std::string_view m) {
    return isWire(m) && m.ends_with("-fine");
}

bool isStandable(std::string_view material) {
    const auto* role = surfaceRole(material);
    return role && (role->role == Grass || role->role == Path);
}

int materialRole(std::string_view m) {
    if (isWindow(m)) return Window;
    if (isLamp(m)) return Lamp;
    if (isNeon(m)) return Neon;
    if (isFineWire(m)) return FineWire;
    if (isWire(m)) return Wire;
    const auto* role = surfaceRole(m);
    return role ? role->role : Plain;
}

RGB materialColor(std::string_view material, const RGB& own, const LandmarkSurfaces& surfaces) {
    const auto* role = surfaceRole(material);
    return role ? surfaces.*(role->surface) : own;
}

std::optional<Emission> materialEmission(std::string_view material, bool night) {
    if (!night) return std::nullopt;
    if (material == "entrance") return Emission{hex("#fff0cd"), 2.4f};
    if (isLamp(material)) return Emission{hex("#ffe7c4"), 1};
    return std::nullopt;
}

RGB floodlightColor() {
    return hex("#f2d9b8");
}

RGB entranceGlowColor() {
    return hex("#ffd9a0");
}

bool isModelName(std::string_view name) {
    static const std::regex pattern("^[a-z0-9]+(-[a-z0-9]+)*\\.[0-9a-f]{12}\\.glb$");
    return std::regex_match(name.begin(), name.end(), pattern);
}

std::optional<Landmark> parseLandmark(const GeometryTileFeature& feature, double lng, double lat) {
    const auto id = text(feature.getValue("id"));
    const auto model = text(feature.getValue("model"));
    if (!id || !model || !isModelName(*model)) return std::nullopt;
    Landmark l;
    l.id = *id;
    const auto name = feature.getValue("name");
    l.name = name && !name->is<NullValue>() ? objects::jsString(*name).value_or(*id) : *id;
    l.model = *model;
    l.lng = lng;
    l.lat = lat;
    l.bearing = number(feature.getValue("bearing")).value_or(0);
    l.scale = number(feature.getValue("scale")).value_or(1);
    l.elevation = number(feature.getValue("elevation")).value_or(0);
    l.minzoom = number(feature.getValue("minzoom")).value_or(14);
    const auto detail = text(feature.getValue("detail"));
    const auto detailZoom = feature.getValue("detailzoom");
    if (detail && isModelName(*detail) && detailZoom) {
        if (const auto zoom = number(detailZoom)) l.detail = Landmark::Detail{*detail, *zoom};
    }
    l.entrances = parseEntrances(text(feature.getValue("entrances")));
    if (const auto replaces = feature.getValue("replaces"); replaces && !replaces->is<NullValue>()) {
        std::istringstream words(objects::jsString(*replaces).value_or(""));
        for (std::string ref; words >> ref;) {
            if (isOsmRef(ref)) l.replaces.push_back(ref);
        }
    }
    if (auto credit = text(feature.getValue("attribution"))) {
        const auto first = credit->find_first_not_of(" \t\n\r");
        if (first != std::string::npos) {
            const auto last = credit->find_last_not_of(" \t\n\r");
            l.attribution = credit->substr(first, last - first + 1);
        }
    }
    return l;
}

std::vector<std::string> creditList(const std::vector<const Landmark*>& drawn) {
    std::set<std::string> credits;
    for (const auto* l : drawn) {
        if (l->attribution) credits.insert(*l->attribution);
    }
    return {credits.begin(), credits.end()};
}

std::string placementKey(const Landmark& l) {
    return l.id + "@" + l.model + "," + objects::jsString(l.lng) + "," + objects::jsString(l.lat) + "," +
           objects::jsString(l.bearing) + "," + objects::jsString(l.scale);
}

std::array<double, 2> lngLatToModel(const Landmark& l, double lng, double lat) {
    const double k = std::cos(l.lat * pi / 180) * metresPerDegree;
    const double b = l.bearing * pi / 180;
    const double east = (lng - l.lng) * k;
    const double south = -(lat - l.lat) * metresPerDegreeLat;
    return {(std::cos(b) * east + std::sin(b) * south) / l.scale, (-std::sin(b) * east + std::cos(b) * south) / l.scale};
}

std::array<double, 2> modelToLngLat(const Landmark& l, double x, double z) {
    const double k = std::cos(l.lat * pi / 180) * metresPerDegree;
    const double b = l.bearing * pi / 180;
    const double east = l.scale * (std::cos(b) * x - std::sin(b) * z);
    const double south = l.scale * (std::sin(b) * x + std::cos(b) * z);
    return {l.lng + east / k, l.lat - south / metresPerDegreeLat};
}

bool insideFootprint(const Landmark& l, const Coverage& coverage, const std::vector<Ring>& rings) {
    const double k = std::cos(l.lat * pi / 180) * metresPerDegree;
    const double b = l.bearing * pi / 180;
    const double c = std::cos(b), s = std::sin(b);
    const double tol = footprintTolerance / l.scale;
    bool any = false;
    for (const auto& ring : rings) {
        std::optional<std::array<double, 2>> last;
        for (const auto& [lng, lat] : ring) {
            const double east = (lng - l.lng) * k;
            const double south = -(lat - l.lat) * metresPerDegreeLat;
            const double x = (c * east + s * south) / l.scale;
            const double z = (-s * east + c * south) / l.scale;
            if (!coveredNear(coverage, x, z, tol)) return false;
            if (last) {
                const auto [lx, lz] = *last;
                const auto steps = static_cast<int>(std::floor(std::hypot(x - lx, z - lz) / coverage.cell));
                for (int i = 1; i <= steps; i++) {
                    const double f = static_cast<double>(i) / (steps + 1);
                    if (!coveredNear(coverage, lx + (x - lx) * f, lz + (z - lz) * f, tol)) return false;
                }
            }
            last = {x, z};
            any = true;
        }
    }
    return any;
}

std::vector<std::array<double, 2>> groundGrid(const Landmark& l, const Footprint& f) {
    const int n = groundGridSize - 1;
    std::vector<std::array<double, 2>> points;
    points.reserve(groundGridSize * groundGridSize);
    for (int j = 0; j <= n; j++) {
        for (int i = 0; i <= n; i++) {
            points.push_back(modelToLngLat(l, f.minX + ((f.maxX - f.minX) * i) / n, f.minZ + ((f.maxZ - f.minZ) * j) / n));
        }
    }
    return points;
}

namespace {

/// The web's `LANDMARK_LIGHT`
constexpr double lampReach = 10;
constexpr std::array<double, 3> lampColor{0.5, 0.36, 0.19};
constexpr double lampGrid = 2;
constexpr double lampPost = 10, lampAloft = 18;
constexpr double glowReach = 1.6;
constexpr std::array<double, 3> glowColor{0.16, 0.115, 0.06};
constexpr std::size_t maxGlows = 4096;
constexpr double signReach = 4, signRise = 0.6, minReach = 6, maxReach = 45;
constexpr double signLight = 0.5, signFull = 3, signHalf = 12, signLeast = 0.03;
constexpr std::size_t maxPools = 512;
constexpr std::size_t lightFloats = 7;

/// Where each lamp's bulb is, in model space: a lamp's vertices averaged per cell of `lampGrid`, in the order the
/// cells are first met (a moving part's vertices are in its node's frame, which a light does not follow)
std::vector<std::array<double, 3>> bulbs(const std::vector<objects::GlbPrimitive>& primitives) {
    std::vector<std::array<double, 3>> found;
    for (const auto& p : primitives) {
        if (!isLamp(p.material) || p.node >= 0) continue;
        std::map<std::array<int64_t, 3>, std::size_t> index;
        std::vector<std::array<double, 4>> cells;
        for (std::size_t i = 0; i + 2 < p.position.size(); i += 3) {
            const std::array<int64_t, 3> key{static_cast<int64_t>(std::floor(p.position[i] / lampGrid)),
                                             static_cast<int64_t>(std::floor(p.position[i + 1] / lampGrid)),
                                             static_cast<int64_t>(std::floor(p.position[i + 2] / lampGrid))};
            const auto [it, fresh] = index.try_emplace(key, cells.size());
            if (fresh) cells.push_back({0, 0, 0, 0});
            auto& cell = cells[it->second];
            cell[0] += p.position[i];
            cell[1] += p.position[i + 1];
            cell[2] += p.position[i + 2];
            cell[3]++;
        }
        for (const auto& [x, y, z, n] : cells) found.push_back({x / n, y / n, z / n});
    }
    return found;
}

} // namespace

std::vector<float> landmarkGlows(const std::vector<objects::GlbPrimitive>& primitives) {
    std::vector<float> out;
    const auto found = bulbs(primitives);
    for (std::size_t i = 0; i < found.size() && i < maxGlows; i++) {
        const auto& b = found[i];
        for (const double v : {b[0], b[1], b[2], glowReach, glowColor[0], glowColor[1], glowColor[2]}) {
            out.push_back(static_cast<float>(v));
        }
    }
    return out;
}

std::vector<float> landmarkPools(const std::vector<objects::GlbPrimitive>& primitives, const std::vector<Halo>& halos) {
    std::vector<double> pools;
    for (const auto& [x, y, z] : bulbs(primitives)) {
        const double share = std::min(1.0, (lampAloft - y) / (lampAloft - lampPost));
        if (share > 0) {
            pools.insert(pools.end(),
                         {x, y, z, lampReach, lampColor[0] * share, lampColor[1] * share, lampColor[2] * share});
        }
    }
    for (const auto& h : halos) {
        const double half = std::hypot(h.u[0], h.u[1], h.u[2]);
        const double height = std::max(h.centre[1], 0.0);
        const double reach = std::min(maxReach, std::max(minReach, half + signReach + height * signRise));
        const double reaching = 1 / (1 + std::pow(height / signHalf, 2));
        if (reaching < signLeast) continue;
        const double light = signLight * h.strength * std::min(1.0, (half * 2) / signFull) * reaching;
        pools.insert(pools.end(),
                     {h.centre[0],
                      h.centre[1],
                      h.centre[2],
                      reach,
                      std::pow(h.color[0], 2.2) * light,
                      std::pow(h.color[1], 2.2) * light,
                      std::pow(h.color[2], 2.2) * light});
    }
    pools.resize(std::min(pools.size(), maxPools * lightFloats));
    return {pools.begin(), pools.end()};
}

} // namespace landmarks
} // namespace mln
