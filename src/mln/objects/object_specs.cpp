#include <mln/objects/object_specs.hpp>

#include <mln/objects/vary.hpp>
#include <mln/util/constants.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <numbers>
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

enum class TreeFamily : uint8_t { Broadleaf, Conifer, Pine, Palm, FanPalm, DatePalm, Blossom };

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

TreeFamily treeFamily(const TileFeature& f) {
    const auto text = [&](const char* key) {
        return f.string(key).value_or("");
    };
    std::string taxon = trim(text("genus") + " " + text("species") + " " + text("taxon"));
    std::ranges::transform(taxon, taxon.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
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
        if (std::ranges::any_of(names, [&](std::string_view name) { return taxon.starts_with(name); })) return family;
    }
    const auto leaf = f.string("leaf_type");
    if (leaf == "needleleaved") return TreeFamily::Conifer;
    if (leaf == "palm") return TreeFamily::Palm;
    return TreeFamily::Broadleaf;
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

const std::vector<ObjectSpec>& objectSpecs() {
    static const std::vector<ObjectSpec> specs{
        {"trees", ObjectSource::Detail, "street_trees", 14.5, std::nullopt, placeTrees},
        {"tree-rows", ObjectSource::Detail, "tree_rows", 14.5, std::nullopt, placeTreeRows},
        {"furniture",
         ObjectSource::Furniture,
         "street_furniture",
         17,
         std::nullopt,
         [](const TileFeature& f, std::vector<ObjectInstance>& out) { placePoint(f, out, furnitureInstance); }},
        {"sports",
         ObjectSource::Detail,
         "sport_pitches",
         16,
         std::nullopt,
         [](const TileFeature& f, std::vector<ObjectInstance>& out) { placePoint(f, out, sportPropInstance); }},
        {"fixtures",
         ObjectSource::Detail,
         "road_glyphs",
         17,
         2000,
         [](const TileFeature& f, std::vector<ObjectInstance>& out) { placePoint(f, out, fixtureInstance); }},
    };
    return specs;
}

std::vector<Placement> placeTile(ObjectSource source, const GeometryTileData& data, const CanonicalTileID& tile) {
    std::vector<Placement> out;
    const auto& specs = objectSpecs();
    for (std::size_t s = 0; s < specs.size(); s++) {
        const auto& spec = specs[s];
        if (spec.source != source) continue;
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
