#include <mln/objects/object_specs.hpp>

#include <mln/objects/lines.hpp>
#include <mln/objects/vary.hpp>
#include <mln/util/constants.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <numbers>
#include <set>
#include <tuple>
#include <unordered_map>

namespace mln {
namespace objects {

namespace {

constexpr double pi = std::numbers::pi;
constexpr double metersPerDegree = 111320;

std::string upper(std::string text) {
    std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
}

std::string trim(std::string_view text) {
    const auto first = text.find_first_not_of(" \t\n\v\f\r");
    if (first == std::string_view::npos) return {};
    const auto last = text.find_last_not_of(" \t\n\v\f\r");
    return std::string(text.substr(first, last - first + 1));
}

// --- Furniture (the web's `furniture.ts`) ---

struct Furniture {
    double height;
    bool needsDirection;
};

const std::unordered_map<std::string, Furniture>& furnitureModels() {
    static const std::unordered_map<std::string, Furniture> models{
        {"waste-basket", {0.94, false}},
        {"recycling", {0.94, false}},
        {"bench", {1.16, true}},
        {"picnic-table", {0.77, true}},
        {"bike-rack", {0.85, false}},
        {"drinking-water", {1.0, false}},
        {"fountain", {2.08, false}},
        {"fountain-jet", {8, false}},
        {"street-lamp", {4.42, false}},
        {"bollard", {0.92, false}},
        {"billboard", {9.1, true}},
    };
    return models;
}

const std::unordered_map<std::string, std::string>& furnitureKinds() {
    static const std::unordered_map<std::string, std::string> kinds{
        {"waste_basket", "waste-basket"},
        {"recycling", "recycling"},
        {"waste_disposal", "recycling"},
        {"bench", "bench"},
        {"picnic_table", "picnic-table"},
        {"bicycle_parking", "bike-rack"},
        {"drinking_water", "drinking-water"},
        {"fountain", "fountain"},
        {"fountain_jet", "fountain-jet"},
        {"street_lamp", "street-lamp"},
        {"bollard", "bollard"},
        {"billboard", "billboard"},
    };
    return kinds;
}

/// A model is authored facing -Z, which the layer turns to +Y, mercator's south.
constexpr double modelRestingBearing = 180;

// --- Trees (the web's `trees.ts`) ---

} // namespace

const std::vector<std::string>& treeModels(TreeFamily family) {
    static const std::map<TreeFamily, std::vector<std::string>> families{
        {TreeFamily::Broadleaf, {"tree-broadleaf-a", "tree-broadleaf-b", "tree-broadleaf-c", "tree-broadleaf-d"}},
        {TreeFamily::Conifer,
         {"tree-conifer-a", "tree-conifer-b", "tree-conifer-c", "tree-conifer-d", "tree-conifer-e", "tree-pine-a"}},
        {TreeFamily::Pine, {"tree-pine-a", "tree-pine-b"}},
        {TreeFamily::Palm, {"tree-palm-a", "tree-palm-b", "tree-palm-c", "tree-palm-fan-b", "tree-palm-date-a"}},
        {TreeFamily::FanPalm, {"tree-palm-fan-a", "tree-palm-fan-b"}},
        {TreeFamily::DatePalm, {"tree-palm-date-a", "tree-palm-date-b"}},
        {TreeFamily::Blossom, {"tree-blossom-a", "tree-blossom-b"}},
    };
    return families.at(family);
}

namespace {

Range treeHeight(TreeFamily family) {
    switch (family) {
        case TreeFamily::Broadleaf:
            return {7, 15};
        case TreeFamily::Conifer:
            return {9, 20};
        case TreeFamily::Pine:
            return {14, 26};
        case TreeFamily::Palm:
            return {8, 16};
        case TreeFamily::FanPalm:
            return {10, 22};
        case TreeFamily::DatePalm:
            return {7, 14};
        case TreeFamily::Blossom:
            return {5, 9};
    }
    return {7, 15};
}

} // namespace

TreeFamily treeFamilyOf(const std::string& genus,
                        const std::string& species,
                        const std::string& taxon,
                        const std::string& leafType) {
    std::string name = trim(genus + " " + species + " " + taxon);
    std::ranges::transform(name, name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    static const std::vector<std::pair<std::vector<std::string_view>, TreeFamily>> genera{
        {{"washingtonia", "sabal", "trachycarpus", "livistona", "chamaerops", "brahea"}, TreeFamily::FanPalm},
        {{"phoenix"}, TreeFamily::DatePalm},
        {{"roystonea", "cocos", "butia", "syagrus", "archontophoenix", "dypsis"}, TreeFamily::Palm},
        {{"pinus"}, TreeFamily::Pine},
        {{"picea",
          "abies",
          "cedrus",
          "juniperus",
          "thuja",
          "taxus",
          "tsuga",
          "larix",
          "cupressus",
          "chamaecyparis",
          "sequoia",
          "cryptomeria",
          "metasequoia",
          "pseudotsuga"},
         TreeFamily::Conifer},
        {{"prunus", "malus", "cercis"}, TreeFamily::Blossom},
    };
    for (const auto& [names, family] : genera) {
        if (std::ranges::any_of(names, [&](std::string_view n) { return name.starts_with(n); })) return family;
    }
    if (leafType == "needleleaved") return TreeFamily::Conifer;
    if (leafType == "palm") return TreeFamily::Palm;
    return TreeFamily::Broadleaf;
}

namespace {

TreeFamily treeFamily(const TileFeature& f) {
    const auto text = [&](const char* key) {
        return f.string(key).value_or("");
    };
    return treeFamilyOf(text("genus"), text("species"), text("taxon"), text("leaf_type"));
}

// --- Sports (the web's `sports.ts`) ---

const std::unordered_map<std::string, double>& sportHeights() {
    static const std::unordered_map<std::string, double> heights{
        {"tennis-net", 1.07},
        {"pickleball-net", 0.92},
        {"volleyball-net", 2.55},
        {"basketball-hoop", 3.95},
        {"soccer-goal", 2.5},
        {"football-goalpost", 12.2},
    };
    return heights;
}

// --- Fixtures (the web's `fixture-sizes.mjs`) ---

constexpr double laneWidth = 3.4;
constexpr double signalPole = 7.0;
constexpr double crossingPole = 4.2;
constexpr double crossbuckPost = 3.9;
constexpr double gatePivot = 1.9;

double gateArm(int lanes) {
    return std::min(11.0, lanes * laneWidth + 0.8);
}

const std::unordered_map<std::string, double>& fixtureHeights() {
    static const std::unordered_map<std::string, double> heights{
        {"signal-1", signalPole},
        {"signal-2", signalPole},
        {"signal-3", signalPole},
        {"signal-4", signalPole},
        {"crossing-gate-1", gatePivot + gateArm(1)},
        {"crossing-gate-2", gatePivot + gateArm(2)},
        {"crossing-gate-3", gatePivot + gateArm(3)},
        {"crossing-lights", crossingPole},
        {"crossbuck", crossbuckPost},
    };
    return heights;
}

// --- Specs ---

void placePoint(const TileFeature& f,
                std::vector<ObjectInstance>& out,
                std::optional<ObjectInstance> (*instance)(const TileFeature&, double, double)) {
    if (const auto at = f.point()) {
        if (auto made = instance(f, (*at)[0], (*at)[1])) out.push_back(std::move(*made));
    }
}

/// The web layer hands `toInstance` the position's index, so a lone tree is seeded `<id>#0`.
void placeTrees(const TileFeature& f, std::vector<ObjectInstance>& out) {
    if (const auto at = f.point()) {
        if (auto made = treeInstance(f, (*at)[0], (*at)[1], "0")) out.push_back(std::move(*made));
    }
}

bool insideTile(const GeometryCoordinate& p) {
    return p.x >= 0 && p.x < util::EXTENT && p.y >= 0 && p.y < util::EXTENT;
}

/// A tree every 9 m along a row, walked over the whole of the tile's piece and seeded by its place along it; the web
/// keeps only the first tile's piece of a row.
void placeTreeRows(const TileFeature& f, std::vector<ObjectInstance>& out) {
    if (f.feature.getType() != FeatureType::LineString) return;
    for (const auto& line : f.feature.getGeometries()) {
        std::vector<std::array<double, 2>> coordinates;
        coordinates.reserve(line.size());
        for (const auto& p : line) coordinates.push_back(f.lngLat(p));
        const auto places = walkLine(coordinates);
        for (std::size_t i = 0; i < places.size(); i++) {
            const auto [lng, lat] = places[i];
            if (auto made = treeInstance(f, lng, lat, jsString(static_cast<double>(i)))) out.push_back(std::move(*made));
        }
    }
}

} // namespace

std::optional<std::string> TileFeature::string(const std::string& key) const {
    const auto v = feature.getValue(key);
    if (!v) return std::nullopt;
    if (const auto* s = v->getString()) return *s;
    return std::nullopt;
}

std::optional<std::string> TileFeature::seed() const {
    if (const auto id = feature.getValue("id"); id && !id->is<NullValue>()) {
        if (auto text = jsString(*id)) return text;
    }
    const auto id = feature.getID();
    if (id.is<NullValue>()) return std::nullopt;
    return id.match([](const std::string& s) -> std::optional<std::string> { return s; },
                    [](uint64_t v) -> std::optional<std::string> { return jsString(static_cast<double>(v)); },
                    [](int64_t v) -> std::optional<std::string> { return jsString(static_cast<double>(v)); },
                    [](double v) -> std::optional<std::string> { return jsString(v); },
                    [](const auto&) -> std::optional<std::string> { return std::nullopt; });
}

std::optional<std::string> TileFeature::key() const {
    const auto id = feature.getID();
    if (!id.is<NullValue>()) {
        if (auto text = id.match([](const std::string& v) -> std::optional<std::string> { return v; },
                                 [](uint64_t v) -> std::optional<std::string> { return jsString(static_cast<double>(v)); },
                                 [](int64_t v) -> std::optional<std::string> { return jsString(static_cast<double>(v)); },
                                 [](double v) -> std::optional<std::string> { return jsString(v); },
                                 [](const auto&) -> std::optional<std::string> { return std::nullopt; })) {
            return text;
        }
    }
    if (const auto value = feature.getValue("id"); value && !value->is<NullValue>()) return jsString(*value);
    return std::nullopt;
}

bool webTileOrder(uint8_t zoomA, const CanonicalTileID& a, uint8_t zoomB, const CanonicalTileID& b) {
    if (zoomA != zoomB) return zoomA < zoomB;
    if (a.y != b.y) return a.y > b.y;
    return a.x > b.x;
}

std::array<double, 2> TileFeature::lngLat(const GeometryCoordinate& p) const {
    const double size = util::EXTENT * std::pow(2.0, tile.z);
    const double x0 = util::EXTENT * static_cast<double>(tile.x);
    const double y0 = util::EXTENT * static_cast<double>(tile.y);
    const double y2 = p.y + y0;
    return {(p.x + x0) * 360 / size - 180, 360 / pi * std::atan(std::exp((180 - y2 * 360 / size) * pi / 180)) - 90};
}

std::optional<std::array<double, 2>> TileFeature::point() const {
    if (feature.getType() != FeatureType::Point) return std::nullopt;
    const auto& geometries = feature.getGeometries();
    if (geometries.size() != 1 || geometries[0].size() != 1) return std::nullopt;
    const auto& p = geometries[0][0];
    if (!insideTile(p)) return std::nullopt;
    return lngLat(p);
}

std::optional<double> bearingOf(const std::optional<Value>& value) {
    if (!value || value->is<NullValue>()) return std::nullopt;
    // A number reads back as itself through its shortest text, so it skips the round trip.
    if (value->is<double>() || value->is<int64_t>() || value->is<uint64_t>()) {
        const auto degrees = tagged(value, -360, 360);
        if (!degrees) return std::nullopt;
        return (*degrees - modelRestingBearing) * pi / 180;
    }
    const auto text = jsString(*value);
    if (!text || text->empty()) return std::nullopt;
    static const std::unordered_map<std::string, double> compass{
        {"N", 0},     {"NNE", 22.5}, {"NE", 45},    {"ENE", 67.5}, {"E", 90},     {"ESE", 112.5},
        {"SE", 135},  {"SSE", 157.5}, {"S", 180},   {"SSW", 202.5}, {"SW", 225},  {"WSW", 247.5},
        {"W", 270},   {"WNW", 292.5}, {"NW", 315},  {"NNW", 337.5},
    };
    const auto key = upper(trim(*text));
    std::optional<double> degrees;
    if (const auto it = compass.find(key); it != compass.end()) {
        degrees = it->second;
    } else {
        degrees = tagged(Value(key), -360, 360);
    }
    if (!degrees) return std::nullopt;
    return (*degrees - modelRestingBearing) * pi / 180;
}

std::optional<ObjectInstance> furnitureInstance(const TileFeature& f, double lng, double lat) {
    const auto kind = f.string("kind");
    if (!kind) return std::nullopt;
    const auto model = furnitureKinds().find(*kind);
    if (model == furnitureKinds().end()) return std::nullopt;
    const auto& spec = furnitureModels().at(model->second);
    const std::string seed = f.seed().value_or(jsString(lng) + "," + jsString(lat));
    const auto heading = bearingOf(f.value("direction"));
    if (!heading && spec.needsDirection) return std::nullopt;
    ObjectInstance instance;
    instance.lng = lng;
    instance.lat = lat;
    instance.height = spec.height;
    instance.spread = spec.height;
    instance.heading = heading ? *heading : hash(seed, 7) * pi * 2;
    instance.shade = 0.94 + hash(seed, 8) * 0.12;
    instance.model = model->second;
    return instance;
}

std::optional<ObjectInstance> treeInstance(const TileFeature& f, double lng, double lat, std::string_view suffix) {
    std::string seed = f.seed().value_or(jsString(lng) + "," + jsString(lat));
    if (!suffix.empty()) seed += "#" + std::string(suffix);
    const auto family = treeFamily(f);

    const auto denotation = f.string("denotation");
    const bool street = denotation == "street" || denotation == "avenue";
    const auto girth = tagged(f.value("circumference"), 0.1, 12);
    double height;
    if (const auto h = tagged(f.value("height"), 1, 90)) {
        height = *h;
    } else if (const auto e = tagged(f.value("est_height"), 1, 90)) {
        height = *e;
    } else if (girth) {
        height = std::min(30.0, *girth * 11);
    } else {
        height = lerp(street ? Range{5, 9.5} : treeHeight(family), hash(seed, 1));
    }

    const auto crown = tagged(f.value("diameter_crown"), 0.5, 40);
    constexpr double crownReference = 12;
    constexpr double crownGrowth = 0.55;
    const double proportion = height > crownReference ? std::pow(crownReference / height, 1 - crownGrowth) : 1;

    ObjectInstance instance;
    instance.lng = lng;
    instance.lat = lat;
    instance.height = height;
    instance.spread = height * proportion * lerp({0.85, 1.15}, hash(seed, 2));
    instance.width = crown;
    instance.heading = hash(seed, 3) * pi * 2;
    instance.shade = 0.88 + hash(seed, 4) * 0.24;
    instance.tint = hash(seed, 6);
    instance.model = pick(treeModels(family), hash(seed, 5));
    return instance;
}

std::vector<std::array<double, 2>> walkLine(const std::vector<std::array<double, 2>>& coordinates,
                                            double spacingMetres,
                                            std::size_t limit) {
    std::vector<std::array<double, 2>> out;
    if (coordinates.empty()) return out;
    double cos = std::cos(coordinates[0][1] * pi / 180);
    if (cos == 0) cos = 1;
    double carry = 0;
    out.push_back(coordinates[0]);
    for (std::size_t i = 1; i < coordinates.size() && out.size() < limit; i++) {
        const auto& from = coordinates[i - 1];
        const auto& to = coordinates[i];
        const double length = std::hypot((to[0] - from[0]) * cos, to[1] - from[1]) * metersPerDegree;
        if (length <= 0) continue;
        double at = spacingMetres - carry;
        while (at < length && out.size() < limit) {
            const double t = at / length;
            out.push_back({from[0] + (to[0] - from[0]) * t, from[1] + (to[1] - from[1]) * t});
            at += spacingMetres;
        }
        carry = std::fmod(carry + length, spacingMetres);
    }
    return out;
}

std::optional<ObjectInstance> sportPropInstance(const TileFeature& f, double lng, double lat) {
    const auto kind = f.string("kind");
    if (!kind) return std::nullopt;
    const auto height = sportHeights().find(*kind);
    if (height == sportHeights().end()) return std::nullopt;
    const auto heading = bearingOf(f.value("direction"));
    if (!heading) return std::nullopt;
    ObjectInstance instance;
    instance.lng = lng;
    instance.lat = lat;
    instance.height = height->second;
    instance.spread = height->second;
    instance.width = tagged(f.value("width"), 0.5, 30);
    instance.heading = *heading;
    instance.shade = 1;
    instance.model = *kind;
    return instance;
}

std::optional<ObjectInstance> fixtureInstance(const TileFeature& f, double lng, double lat) {
    const auto glyph = f.string("glyph");
    if (!glyph) return std::nullopt;
    const auto height = fixtureHeights().find(*glyph);
    const auto direction = f.value("direction");
    if (height == fixtureHeights().end() || !direction) return std::nullopt;
    const auto degrees = numericValue<double>(*direction);
    if (!degrees) return std::nullopt;
    ObjectInstance instance;
    instance.lng = lng;
    instance.lat = lat;
    instance.height = height->second;
    instance.spread = height->second;
    instance.heading = *degrees * pi / 180;
    instance.shade = 1;
    instance.model = *glyph;
    return instance;
}

namespace {

DeckMeeting lineDeckMeeting(const ObjectInstance& instance) {
    static const std::set<std::string, std::less<>> onDecks = {
        "catenary-mast", "catenary-wires", "guard-rail-span", "fence-span", "fence-post"};
    // A wall or hedge drawn where a deck passes close over it is the bridge's own, or buried in it
    static const std::set<std::string, std::less<>> clearOfDecks = {"wall-span", "hedge-span"};
    if (onDecks.contains(instance.model)) return DeckMeeting::Along;
    if (clearOfDecks.contains(instance.model)) return DeckMeeting::Clear;
    return DeckMeeting::None;
}

} // namespace

const std::vector<ObjectSpec>& objectSpecs() {
    static const std::vector<ObjectSpec> specs{
        {"trees", ObjectSource::Detail, "street_trees", 14.5, std::nullopt, placeTrees, true, true},
        {"tree-rows", ObjectSource::Detail, "tree_rows", 14.5, std::nullopt, placeTreeRows, true, true},
        {"furniture",
         ObjectSource::Furniture,
         "street_furniture",
         17,
         std::nullopt,
         [](const TileFeature& f, std::vector<ObjectInstance>& out) { placePoint(f, out, furnitureInstance); },
         true,
         false,
         [](const ObjectInstance&) { return DeckMeeting::Point; }},
        {"sports",
         ObjectSource::Detail,
         "sport_pitches",
         16,
         std::nullopt,
         [](const TileFeature& f, std::vector<ObjectInstance>& out) { placePoint(f, out, sportPropInstance); }},
        {"golf", ObjectSource::Detail, "golf_features", 17, std::nullopt, nullptr},
        {"forest", ObjectSource::Basemap, "landcover", 14, std::nullopt, nullptr, false, true},
        {"lines", ObjectSource::Detail, "object_lines", 16, 8000, nullptr, false, false, lineDeckMeeting},
        {"areas", ObjectSource::Detail, "object_areas", 16, std::nullopt, nullptr, false, true},
        {"solar", ObjectSource::Detail, "object_areas", 17, 5000, nullptr, false},
        {"fixtures",
         ObjectSource::Detail,
         "road_glyphs",
         17,
         2000,
         [](const TileFeature& f, std::vector<ObjectInstance>& out) { placePoint(f, out, fixtureInstance); }},
    };
    return specs;
}

bool anySpecAt(ObjectSource source, double zoom) {
    return std::ranges::any_of(objectSpecs(), [&](const ObjectSpec& s) { return s.source == source && zoom >= s.minzoom; });
}

namespace {

uint8_t specIndex(std::string_view name) {
    const auto& specs = objectSpecs();
    for (std::size_t i = 0; i < specs.size(); i++) {
        if (specs[i].name == name) return static_cast<uint8_t>(i);
    }
    return 0;
}

/// Kept to the budget nearest the view's centre, as the web trims its candidates.
template <typename T, typename Position>
void trimToBudget(std::vector<T>& items, std::size_t budget, const View& view, const Position& position) {
    if (items.size() <= budget) return;
    const double lngScale = std::cos(view.center[1] * pi / 180);
    const auto away = [&](const T& item) {
        const auto [lng, lat] = position(item);
        return std::pow((lng - view.center[0]) * lngScale, 2) + std::pow(lat - view.center[1], 2);
    };
    std::ranges::stable_sort(items, [&](const T& a, const T& b) { return away(a) < away(b); });
    items.resize(budget);
}

bool inView(const View& view, double lng, double lat) {
    if (!view.bounds) return true;
    const auto [w, s, e, n] = *view.bounds;
    const double pad = std::max(e - w, n - s) * 0.35;
    return lng >= w - pad && lng <= e + pad && lat >= s - pad && lat <= n + pad;
}

} // namespace

std::vector<Placement> gatherSpecs(const Gather& gather,
                                   GatherMemory& memory,
                                   const std::function<bool(const std::string&)>& hasModel) {
    std::vector<Placement> out;
    const double zoom = gather.view.zoom;
    const auto emit = [&](std::string_view spec, std::vector<ObjectInstance>&& instances) {
        const auto index = specIndex(spec);
        for (auto& instance : instances) out.push_back({std::move(instance), index, {}});
    };

    // The ways, buildings, water and open ground a planting keeps clear of (the web's `exclusionsFor` and
    // `builtExclusionsFor`), built when first wanted.
    // They depend on the tiles alone, so gathers over the same tiles share them.
    const std::string tilesKey = gather.cache ? gather.cache->tiles : std::string();
    if (tilesKey.empty() || tilesKey != memory.exclusionsTiles) {
        memory.open.reset();
        memory.built.reset();
        memory.exclusionsTiles = tilesKey;
    }
    auto& open = memory.open;
    auto& built = memory.built;
    const auto tileBoundsOf = [](const CanonicalTileID& id) -> Bounds {
        const double inv = 1.0 / std::pow(2.0, id.z);
        return {id.x * inv, id.y * inv, (id.x + 1) * inv, (id.y + 1) * inv};
    };
    const auto overlapsAny = [](const Bounds& b, const std::vector<Bounds>& regions) {
        if (regions.empty()) return false;
        return std::ranges::any_of(regions, [&](const Bounds& r) {
            return b.maxX >= r.minX && b.minX <= r.maxX && b.maxY >= r.minY && b.minY <= r.maxY;
        });
    };
    const auto readRegion = [&](ObjectSource source,
                                const char* layerName,
                                const std::vector<Bounds>& regions,
                                const std::function<bool(const SourceFeature&)>& keep,
                                std::vector<SourceFeature>& storage) {
        const auto it = gather.tiles.find(source);
        if (it == gather.tiles.end()) return;
        for (const auto& tile : it->second) {
            if (!tile.data || !overlapsAny(tileBoundsOf(tile.id), regions)) continue;
            std::shared_ptr<const GeometryTileLayer> layer = tile.data->getLayer(layerName);
            if (!layer) continue;
            for (std::size_t i = 0; i < layer->featureCount(); i++) {
                SourceFeature f{layer, layer->getFeature(i), tile.id, tile.zoom, tile.data, nullptr, nullptr, nullptr};
                if (!keep(f)) continue;
                const auto fb = f.featureBounds();
                if (!fb || !overlapsAny(*fb, regions)) continue;
                storage.push_back(std::move(f));
            }
        }
    };
    const auto padRegion = [&](Bounds b) -> Bounds {
        const double pad = 64 * mercatorMetre;
        return {b.minX - pad, b.minY - pad, b.maxX + pad, b.maxY + pad};
    };
    const auto all = [](const SourceFeature&) {
        return true;
    };
    ExclusionSource exclusions{
        .open = [&]() -> const Exclusions& {
            if (!open) {
                // Only decode exclusion features overlapping planted wood/scrub polygon bounds.
                std::vector<Bounds> regions;
                if (zoom >= 14) {
                    for (const auto& f : gather.features(ObjectSource::Basemap, "landcover")) {
                        if (f.string("class") == "wood") {
                            regions.push_back(padRegion(f.featureBounds().value_or(f.tileBounds())));
                        }
                    }
                }
                if (zoom >= 16) {
                    for (const auto& f : gather.features(ObjectSource::Detail, "object_areas")) {
                        if (f.string("kind") == "scrub") {
                            regions.push_back(padRegion(f.featureBounds().value_or(f.tileBounds())));
                        }
                    }
                }
                if (regions.empty()) {
                    open = Exclusions{};
                    return *open;
                }
                std::vector<SourceFeature> ways;
                readRegion(ObjectSource::Basemap, "transportation", regions, all, ways);
                std::vector<SourceFeature> areaStorage;
                readRegion(ObjectSource::Basemap, "building", regions, all, areaStorage);
                readRegion(ObjectSource::Basemap, "water", regions, all, areaStorage);
                static const std::set<std::string> openLanduse{
                    "pitch", "stadium", "playground", "track", "parking", "cemetery"};
                readRegion(
                    ObjectSource::Basemap,
                    "landuse",
                    regions,
                    [](const SourceFeature& f) {
                        const auto c = f.string("class");
                        return c && openLanduse.contains(*c);
                    },
                    areaStorage);
                readRegion(
                    ObjectSource::Detail,
                    "object_areas",
                    regions,
                    [](const SourceFeature& f) { return f.string("kind") == "solar"; },
                    areaStorage);
                readRegion(
                    ObjectSource::Detail,
                    "sport_pitches",
                    regions,
                    [](const SourceFeature& f) { return f.string("kind") == "surface"; },
                    areaStorage);
                readRegion(ObjectSource::Detail, "parking_areas", regions, all, areaStorage);
                std::vector<const SourceFeature*> areas;
                areas.reserve(areaStorage.size());
                for (const auto& f : areaStorage) areas.push_back(&f);
                open = buildExclusions(ways, areas);
            }
            return *open;
        },
        .built = [&]() -> const Exclusions& {
            if (!built) {
                std::vector<Bounds> regions;
                if (zoom >= 17) {
                    for (const auto& f : gather.features(ObjectSource::Detail, "object_areas")) {
                        if (f.string("kind") == "solar") {
                            regions.push_back(padRegion(f.featureBounds().value_or(f.tileBounds())));
                        }
                    }
                }
                if (regions.empty()) {
                    built = Exclusions{};
                    return *built;
                }
                std::vector<SourceFeature> ways;
                readRegion(ObjectSource::Basemap, "transportation", regions, all, ways);
                std::vector<SourceFeature> areaStorage;
                readRegion(ObjectSource::Basemap, "building", regions, all, areaStorage);
                readRegion(ObjectSource::Basemap, "water", regions, all, areaStorage);
                std::vector<const SourceFeature*> areas;
                areas.reserve(areaStorage.size());
                for (const auto& f : areaStorage) areas.push_back(&f);
                built = buildExclusions(ways, areas);
            }
            return *built;
        },
    };

    // Golf flags (the web's `golf.ts`): on each pin, or in the middle of a green without one.
    if (zoom >= 17) {
        const auto& features = gather.features(ObjectSource::Detail, "golf_features");
        const auto siteKey = [](const SourceFeature& f) {
            return f.string("kind").value_or("undefined") + ":" + f.id().value_or("undefined");
        };
        const auto insidePolygon = [](const LngLat& p, const std::vector<std::vector<LngLat>>& rings) {
            bool hit = false;
            for (const auto& ring : rings) {
                for (std::size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
                    const auto& a = ring[i];
                    const auto& b = ring[j];
                    if ((a[1] > p[1]) != (b[1] > p[1]) && p[0] < (b[0] - a[0]) * (p[1] - a[1]) / (b[1] - a[1]) + a[0]) hit = !hit;
                }
            }
            return hit;
        };
        std::map<std::string, LngLat> pins;
        std::vector<std::string> pinOrder;
        std::map<std::string, std::vector<std::vector<std::vector<LngLat>>>> greens;
        std::vector<std::string> greenOrder;
        for (const auto& f : features) {
            const auto kind = f.string("kind");
            if (!f.id()) continue;
            if (kind == "pin" && f.type() == FeatureType::Point) {
                if (const auto at = f.point()) {
                    const auto key = siteKey(f);
                    if (!pins.contains(key)) pinOrder.push_back(key);
                    pins[key] = *at;
                }
            } else if (kind == "green" && f.type() == FeatureType::Polygon) {
                const auto key = siteKey(f);
                if (!greens.contains(key)) greenOrder.push_back(key);
                for (auto& polygon : f.lngLatPolygons()) greens[key].push_back(std::move(polygon));
            }
        }
        std::map<std::string, LngLat> sites = pins;
        for (const auto& key : greenOrder) {
            const auto& polygons = greens.at(key);
            const bool pinned = std::ranges::any_of(pins, [&](const auto& pin) {
                return std::ranges::any_of(polygons, [&](const auto& rings) { return insidePolygon(pin.second, rings); });
            });
            if (pinned) continue;
            double west = INFINITY, south = INFINITY, east = -INFINITY, north = -INFINITY;
            for (const auto& rings : polygons) {
                for (const auto& ring : rings) {
                    for (const auto& [lng, lat] : ring) {
                        west = std::min(west, lng);
                        east = std::max(east, lng);
                        south = std::min(south, lat);
                        north = std::max(north, lat);
                    }
                }
            }
            LngLat centre{(west + east) / 2, (south + north) / 2};
            if (!std::ranges::any_of(polygons, [&](const auto& rings) { return insidePolygon(centre, rings); })) {
                std::optional<LngLat> best;
                double width = 0;
                for (const auto& rings : polygons) {
                    std::vector<double> crossings;
                    for (const auto& ring : rings) {
                        for (std::size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
                            const auto [xi, yi] = ring[i];
                            const auto [xj, yj] = ring[j];
                            if ((yi > centre[1]) != (yj > centre[1])) crossings.push_back(xi + ((centre[1] - yi) * (xj - xi)) / (yj - yi));
                        }
                    }
                    std::ranges::sort(crossings);
                    for (std::size_t k = 0; k + 1 < crossings.size(); k += 2) {
                        if (crossings[k + 1] - crossings[k] <= width) continue;
                        width = crossings[k + 1] - crossings[k];
                        best = LngLat{(crossings[k] + crossings[k + 1]) / 2, centre[1]};
                    }
                }
                centre = best.value_or(polygons[0][0][0]);
            }
            sites[key] = centre;
        }
        std::vector<ObjectInstance> instances;
        std::set<std::string> seen;
        for (const auto& f : features) {
            const auto id = f.id();
            if (id && !seen.insert(*id).second) continue;
            const auto kind = f.string("kind");
            if (kind != "pin" && kind != "green") continue;
            const auto site = sites.find(siteKey(f));
            if (site == sites.end()) continue;
            const auto [lng, lat] = site->second;
            constexpr double flagHeight = 2.13 * 2.5;
            ObjectInstance o;
            o.lng = lng;
            o.lat = lat;
            o.height = flagHeight;
            o.spread = flagHeight;
            o.heading = hash(id.value_or(jsString(lng) + "," + jsString(lat)), 7) * pi * 2;
            o.shade = 1;
            o.model = "golf-flag";
            instances.push_back(std::move(o));
        }
        emit("golf", std::move(instances));
    }

    // Woods (the web's `forest.ts`), with what grows in each from the detail bundle's `woods`.
    if (zoom >= 14) {
        std::unordered_map<std::string, std::pair<std::optional<std::string>, std::optional<std::string>>> woods;
        for (const auto& f : gather.features(ObjectSource::Detail, "woods")) {
            if (const auto id = f.id()) woods.emplace(*id, std::make_pair(f.string("genus"), f.string("leaf_type")));
        }
        const PlantedSpec forest{
            .source = ObjectSource::Basemap,
            .sourceLayer = "landcover",
            .minzoom = 14,
            .budget = std::nullopt,
            .falloffFull = 18000,
            .sparseBelow = 15,
            .grid = [](const SourceFeature& f) -> std::optional<Grid> {
                if (f.string("class") == "wood") return Grid{13, 13, 0.8};
                return std::nullopt;
            },
            .clear = [](const SourceFeature&) { return true; },
            .instance = [&](const SourceFeature& f, double lng, double lat, int32_t i, int32_t j, const PlantedPlace& place)
                -> std::optional<ObjectInstance> {
                std::optional<std::string> genus, leaf;
                if (const auto id = f.id()) {
                    if (const auto it = woods.find(*id); it != woods.end()) std::tie(genus, leaf) = it->second;
                }
                return forestTree(lng, lat, i, j, place, genus, leaf, hasModel);
            },
        };
        std::vector<ObjectInstance> instances;
        runPlanted(forest, gather, memory.forest, exclusions, instances);
        emit("forest", std::move(instances));
    }

    // Lines (the web's `lines.ts`), and the power network rejoined over every tile.
    if (zoom >= 16) {
        const auto& features = gather.features(ObjectSource::Detail, "object_lines");
        std::vector<ObjectInstance> instances;
        std::vector<const SourceFeature*> power;
        for (const auto& f : features) {
            const auto kind = f.string("kind");
            if (isPowerKind(kind)) {
                power.push_back(&f);
                continue;
            }
            if (!kind) continue;
            for (const auto& piece : f.pieces()) {
                for (const auto& p : placeLine(*kind, piece.lines, piece.degrees)) {
                    instances.push_back(lineInstance(*kind, f.value("height"), p));
                }
            }
        }
        for (auto& o : powerNetwork(power)) instances.push_back(std::move(o));
        trimToBudget(instances, 8000, gather.view, [](const ObjectInstance& o) { return std::array<double, 2>{o.lng, o.lat}; });
        emit("lines", std::move(instances));
    }

    // Planted areas (the web's `areas.ts`): scrub, shrubbery, flower beds and lone shrubs.
    if (zoom >= 16) {
        static const std::unordered_map<std::string, Grid> grids{
            {"scrub", {5, 5, 0.85}}, {"shrubbery", {1.6, 1.6, 0.25}}, {"flowerbed", {1.3, 1.3, 0.7}}};
        const PlantedSpec areas{
            .source = ObjectSource::Detail,
            .sourceLayer = "object_areas",
            .minzoom = 16,
            .budget = std::nullopt,
            .falloffFull = 18000,
            .sparseBelow = std::nullopt,
            .grid = [](const SourceFeature& f) -> std::optional<Grid> {
                const auto kind = f.string("kind");
                if (!kind) return std::nullopt;
                const auto it = grids.find(*kind);
                return it == grids.end() ? std::nullopt : std::optional<Grid>(it->second);
            },
            .clear = [](const SourceFeature& f) { return f.string("kind") == "scrub"; },
            .instance = [](const SourceFeature& f, double lng, double lat, int32_t i, int32_t j, const PlantedPlace&) {
                return areaObject(f.string("kind").value_or(""), lng, lat, i, j, f.string("shape"));
            },
        };
        std::vector<ObjectInstance> instances;
        runPlanted(areas, gather, memory.areas, exclusions, instances);
        emit("areas", std::move(instances));
    }

    // Solar arrays (the web's `solar.ts`), laid in rows clear of the ways and buildings.
    if (zoom >= 17) {
        std::vector<SolarRow> rows;
        for (const auto& f : gather.features(ObjectSource::Detail, "object_areas")) {
            if (f.string("kind") != "solar") continue;
            for (const auto& piece : f.pieces()) {
                for (const auto& row : solarRows(piece.polygons, piece.bounds, &exclusions.built())) {
                    if (inView(gather.view, row.lng, row.lat)) rows.push_back(row);
                }
            }
        }
        trimToBudget(rows, 5000, gather.view, [](const SolarRow& r) { return std::array<double, 2>{r.lng, r.lat}; });
        std::vector<ObjectInstance> instances;
        for (const auto& row : rows) instances.push_back(solarRow(row));
        emit("solar", std::move(instances));
    }
    return out;
}

std::vector<Placement> placeTile(ObjectSource source, const GeometryTileData& data, const CanonicalTileID& tile) {
    std::vector<Placement> out;
    const auto& specs = objectSpecs();
    for (std::size_t s = 0; s < specs.size(); s++) {
        const auto& spec = specs[s];
        if (spec.source != source || !spec.place) continue;
        const auto layer = data.getLayer(std::string(spec.sourceLayer));
        if (!layer) continue;
        std::vector<ObjectInstance> instances;
        for (std::size_t i = 0; i < layer->featureCount(); i++) {
            const auto feature = layer->getFeature(i);
            const TileFeature tileFeature{*feature, tile};
            spec.place(tileFeature, instances);
            std::string key;
            if (spec.distinct) {
                if (const auto id = tileFeature.key()) key = std::string(spec.sourceLayer) + ":" + *id;
            }
            for (auto& instance : instances) out.push_back({std::move(instance), static_cast<uint8_t>(s), key});
            instances.clear();
        }
    }
    return out;
}

} // namespace objects
} // namespace mln
