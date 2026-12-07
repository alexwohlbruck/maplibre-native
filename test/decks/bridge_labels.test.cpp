#include <mln/test/util.hpp>

#include <mln/decks/bridge_labels.hpp>
#include <mln/decks/deck_geometry.hpp>
#include <mln/decks/footprints.hpp>
#include <mln/util/io.hpp>
#include <mln/util/rapidjson.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>

using namespace mln::decks;
using mapbox::geometry::line_string;
using mapbox::geometry::multi_line_string;
using mapbox::geometry::multi_polygon;
using mln::JSDocument;
using mln::JSValue;

namespace {

/// A deck between lng 0.001 and 0.002 whose surface climbs 10 m per 0.001°.
std::optional<double> climbing(double lng, double) {
    if (lng >= 0.001 && lng <= 0.002) return 20 + (lng - 0.001) * 10000;
    return std::nullopt;
}

line_string<double> lineOf(std::initializer_list<LngLat> points) {
    line_string<double> out;
    for (const auto& [x, y] : points) out.push_back({x, y});
    return out;
}

Feature feature(mapbox::feature::property_map properties, mapbox::geometry::geometry<double> geometry) {
    Feature f{std::move(geometry)};
    f.properties = std::move(properties);
    return f;
}

const SurfaceAt never = [](double, double) -> std::optional<double> {
    throw std::runtime_error("sampled");
};

multi_polygon<double> square() {
    mapbox::geometry::linear_ring<double> ring{
        {0.001, -0.0001}, {0.002, -0.0001}, {0.002, 0.0001}, {0.001, 0.0001}, {0.001, -0.0001}};
    return {{std::move(ring)}};
}

std::string name(const Feature& f) {
    return f.properties.at("name").get<std::string>();
}

} // namespace

TEST(BridgeLabels, KeepsOnlyTheStretchOverTheDeckWithItsHeights) {
    const auto stretches = deckStretches({{0, 0}, {0.003, 0}}, climbing, 10);
    ASSERT_EQ(stretches.size(), 1u);
    const auto& stretch = stretches[0];
    EXPECT_GE(stretch.front()[0], 0.001);
    EXPECT_LE(stretch.back()[0], 0.002);
    // Within one sample step's climb of the deck's ends.
    EXPECT_LT(std::abs(stretch.front()[2] - 20), 1);
    EXPECT_LT(std::abs(stretch.back()[2] - 30), 1);
}

TEST(BridgeLabels, SplitsALineThatCrossesTwoDecks) {
    const SurfaceAt twoDecks = [](double lng, double) -> std::optional<double> {
        if ((lng > 0.001 && lng < 0.002) || (lng > 0.003 && lng < 0.004)) return 15;
        return std::nullopt;
    };
    EXPECT_EQ(deckStretches({{0, 0}, {0.005, 0}}, twoDecks, 10).size(), 2u);
}

TEST(BridgeLabels, FindsTheDecksEitherSideOfALineDrawnDownTheMedian) {
    const SurfaceAt carriageways = [](double, double lat) -> std::optional<double> {
        if (std::abs(std::abs(lat) - 0.00006) < 0.00002) return 25;
        return std::nullopt;
    };
    const auto stretches = deckStretches({{0, 0}, {0.001, 0}}, carriageways, 10);
    ASSERT_FALSE(stretches.empty());
    EXPECT_TRUE(std::all_of(stretches[0].begin(), stretches[0].end(), [](const Sample& s) { return s[2] == 25; }));
}

TEST(BridgeLabels, ALineClearOfEveryDeckHasNone) {
    EXPECT_TRUE(deckStretches({{0.01, 0}, {0.02, 0}}, climbing).empty());
}

TEST(BridgeLabels, ALineAlongTheBridgeRidesItEitherWay) {
    const auto rides = ridesBridges({{{0, 0}, {0.003, 0}}});
    EXPECT_TRUE(rides({0.001, 0.00002}, {1, 0}));
    EXPECT_TRUE(rides({0.001, 0.00002}, {-1, 0.05}));
}

TEST(BridgeLabels, ALineCrossingBeneathTheBridgeDoesNotRideIt) {
    EXPECT_FALSE(ridesBridges({{{0, 0}, {0.003, 0}}})({0.001, 0}, {0, 1}));
}

TEST(BridgeLabels, ALineAlongsideTheBridgePastTheDeckDoesNotRideIt) {
    EXPECT_FALSE(ridesBridges({{{0, 0}, {0.003, 0}}})({0.001, 0.0002}, {1, 0}));
}

TEST(BridgeLabels, RaisesANameOnlyWhereItRides) {
    const std::vector<Feature> under{
        feature({{"name", std::string("Water St")}}, lineOf({{0.0015, -0.001}, {0.0015, 0.001}}))};
    const auto bridges = ridesBridges({{{0.001, 0}, {0.002, 0}}});
    const DeckReach everywhere{.boxes = {{0.001, -0.001, 0.002, 0.001}}, .near = [](double, double) {
                                   return true;
                               }};
    EXPECT_TRUE(raisedLabelFeatures(
                    under, everywhere, [](double, double) { return std::optional<double>(30); }, bridges)
                    .empty());
}

TEST(BridgeLabels, EncodeProfileWritesTheFirstPointWholeAndTheRestAsDeltas) {
    EXPECT_EQ(encodeProfile({{-73.99, 40.7, 31.24}, {-73.9899, 40.7001, 31.5}}),
              "-739900000,407000000,312,1000,1000,315");
}

TEST(BridgeLabels, CopiesTheStretchOverADeckWithItsProfileAndProperties) {
    const std::vector<Feature> names{feature({{"name", std::string("Brooklyn Bridge")}}, lineOf({{0, 0}, {0.003, 0}}))};
    const auto raised = raisedLabelFeatures(names, deckReach(square()), climbing);
    ASSERT_EQ(raised.size(), 1u);
    EXPECT_EQ(name(raised[0]), "Brooklyn Bridge");
    const auto& elevation = raised[0].properties.at("elevation").get<std::string>();
    const auto first = elevation.find(',');
    ASSERT_NE(first, std::string::npos);
    EXPECT_TRUE(std::all_of(elevation.begin(), elevation.begin() + first, [](char c) { return std::isdigit(c); }));
    EXPECT_EQ(elevation.substr(first, 4), ",0,2");
    EXPECT_EQ(elevation[first + 6], ',');
}

TEST(BridgeLabels, CopiesALineRepeatedAcrossTilesOnce) {
    const auto brooklyn = feature({{"name", std::string("Brooklyn Bridge")}}, lineOf({{0, 0}, {0.003, 0}}));
    const std::vector<Feature> twice{brooklyn, brooklyn};
    EXPECT_EQ(raisedLabelFeatures(twice, deckReach(square()), climbing).size(), 1u);
}

TEST(BridgeLabels, NeverSamplesALineClearOfEveryDeck) {
    const std::vector<Feature> away{feature({{"name", std::string("Brooklyn Bridge")}}, lineOf({{1, 1}, {1.1, 1}}))};
    EXPECT_TRUE(raisedLabelFeatures(away, deckReach(square()), never).empty());
}

namespace {

DeckReach diagonalReach() {
    const DeckLine diagonal{.points = {mercator(-74, 40.7), mercator(-73.99, 40.71)}, .edges = {6, 6}};
    return deckReach(deckFootprints(std::span(&diagonal, 1)));
}

} // namespace

TEST(BridgeLabels, DeckReachHoldsTheGroundAlongADeckAndBesideIt) {
    const auto reach = diagonalReach();
    EXPECT_TRUE(reach.near(-73.995, 40.705));
    EXPECT_TRUE(reach.near(-73.995, 40.7051));
}

TEST(BridgeLabels, DeckReachLeavesOutTheCornersOfADiagonalDecksBox) {
    const auto reach = diagonalReach();
    EXPECT_FALSE(reach.near(-73.991, 40.701));
    EXPECT_FALSE(reach.near(-73.999, 40.709));
}

TEST(BridgeLabels, NeverSamplesALineThatCrossesADecksBoxClearOfTheDeck) {
    const std::vector<Feature> street{feature({}, lineOf({{-73.992, 40.7005}, {-73.9905, 40.702}}))};
    EXPECT_TRUE(raisedLabelFeatures(street, diagonalReach(), never).empty());
}

TEST(BridgeLabels, RaisedTileLabelsRaisesANameOnlyAlongABridgeOfItsTile) {
    const auto along = feature({{"name", std::string("Brooklyn Bridge")}}, lineOf({{0, 0}, {0.003, 0}}));
    const auto beneath = feature({{"name", std::string("Water Street")}}, lineOf({{0.0015, -0.001}, {0.0015, 0.001}}));
    const auto decks = deckReach(square());

    const std::vector<Feature> bridges{feature({{"brunnel", std::string("bridge")}}, along.geometry)};
    const std::vector<Feature> names{along, beneath};
    const auto raised = raisedTileLabels(bridges, names, decks, climbing);
    EXPECT_EQ(raised.transportation.size(), 1u);
    ASSERT_EQ(raised.transportationName.size(), 1u);
    EXPECT_EQ(name(raised.transportationName[0]), "Brooklyn Bridge");

    const std::vector<Feature> roads{feature({}, along.geometry)};
    const std::vector<Feature> alongOnly{along};
    const auto flat = raisedTileLabels(roads, alongOnly, decks, climbing);
    EXPECT_TRUE(flat.transportation.empty());
    EXPECT_TRUE(flat.transportationName.empty());
}

TEST(BridgeLabels, NamesTheRaisedSourcesAndLayers) {
    EXPECT_EQ(raisedSource(raisedSourceLayers[1]), "bridge-labels:transportation_name");
    EXPECT_EQ(raisedLayerId("Road labels"), "Road labels:raised");
}

TEST(BridgeLabels, StretchFootprintsCoverTheGroundUnderEachRaisedStretch) {
    const std::vector<Feature> stretches{feature({}, lineOf({{0, 0}, {0.001, 0}}))};
    const auto footprints = stretchFootprints(stretches);
    ASSERT_EQ(footprints.size(), 1u);
    double minLat = 90, maxLat = -90;
    for (const auto& p : footprints[0][0]) {
        minLat = std::min(minLat, p.y);
        maxLat = std::max(maxLat, p.y);
    }
    EXPECT_LT(minLat, -0.00005);
    EXPECT_GT(maxLat, 0.00005);
}

namespace {

mapbox::feature::value valueOf(const JSValue& v) {
    if (v.IsString()) return std::string(v.GetString());
    if (v.IsBool()) return v.GetBool();
    if (v.IsUint64()) return v.GetUint64();
    if (v.IsInt64()) return v.GetInt64();
    if (v.IsNumber()) return v.GetDouble();
    return mapbox::feature::null_value;
}

mapbox::feature::property_map propertiesOf(const JSValue& v) {
    mapbox::feature::property_map out;
    for (const auto& member : v.GetObject()) out.emplace(member.name.GetString(), valueOf(member.value));
    return out;
}

line_string<double> lineOf(const JSValue& v) {
    line_string<double> out;
    for (const auto& p : v.GetArray()) out.push_back({p[0].GetDouble(), p[1].GetDouble()});
    return out;
}

mapbox::geometry::geometry<double> geometryOf(const JSValue& v) {
    if (std::string(v["type"].GetString()) == "LineString") return lineOf(v["coordinates"]);
    multi_line_string<double> out;
    for (const auto& line : v["coordinates"].GetArray()) out.push_back(lineOf(line));
    return out;
}

std::vector<Feature> featuresOf(const JSValue& v) {
    std::vector<Feature> out;
    for (const auto& f : v.GetArray()) out.push_back(feature(propertiesOf(f["properties"]), geometryOf(f["geometry"])));
    return out;
}

void expectClose(double actual, double expected, const std::string& what) {
    EXPECT_NEAR(actual, expected, std::max(1e-12, std::abs(expected) * 1e-6)) << what;
}

void expectPolygons(const multi_polygon<double>& actual, const JSValue& expected, const std::string& what) {
    const auto& polygons = expected["coordinates"].GetArray();
    ASSERT_EQ(actual.size(), polygons.Size()) << what;
    for (rapidjson::SizeType i = 0; i < polygons.Size(); i++) {
        const auto& ring = polygons[i][0].GetArray();
        ASSERT_EQ(actual[i][0].size(), ring.Size()) << what;
        for (rapidjson::SizeType k = 0; k < ring.Size(); k++) {
            expectClose(actual[i][0][k].x, ring[k][0].GetDouble(), what);
            expectClose(actual[i][0][k].y, ring[k][1].GetDouble(), what);
        }
    }
}

void expectFeatures(const std::vector<Feature>& actual, const JSValue& expected, const std::string& what) {
    ASSERT_EQ(actual.size(), expected.Size()) << what;
    for (rapidjson::SizeType i = 0; i < expected.Size(); i++) {
        const auto& f = actual[i];
        EXPECT_EQ(f.properties, propertiesOf(expected[i]["properties"])) << what;
        ASSERT_TRUE(f.geometry.is<line_string<double>>()) << what;
        const auto& line = f.geometry.get<line_string<double>>();
        const auto& coordinates = expected[i]["geometry"]["coordinates"].GetArray();
        ASSERT_EQ(line.size(), coordinates.Size()) << what;
        for (rapidjson::SizeType k = 0; k < coordinates.Size(); k++) {
            expectClose(line[k].x, coordinates[k][0].GetDouble(), what);
            expectClose(line[k].y, coordinates[k][1].GetDouble(), what);
        }
    }
}

} // namespace

// test/fixtures/parchment/decks/bridge_labels.json is the web's raisedTileLabels (scripts/parchment/
// deck-ground-goldens.ts) for a bridge road, a street beneath it and a name drawn down its median.
TEST(BridgeLabels, MatchesTheWeb) {
    JSDocument json;
    json.Parse<rapidjson::kParseFullPrecisionFlag>(
        mln::util::read_file("test/fixtures/parchment/decks/bridge_labels.json").c_str());
    ASSERT_FALSE(json.HasParseError());
    const SurfaceAt surfaceAt = [](double lng, double lat) -> std::optional<double> {
        if (lng >= 0.001 && lng <= 0.002 && std::abs(lat) <= 0.00005) return 20 + (lng - 0.001) * 10000 + lat * 20000;
        return std::nullopt;
    };
    const auto& d = json["deck"];
    std::vector<Point> points;
    for (const auto& p : d["points"].GetArray()) points.push_back({p[0].GetDouble(), p[1].GetDouble()});
    const DeckLine deck{.points = points, .edges = {d["edges"][0].GetDouble(), d["edges"][1].GetDouble()}};
    const auto footprints = deckFootprints(std::span(&deck, 1));
    expectPolygons(footprints, json["footprints"], "footprints");

    const auto roads = featuresOf(json["roads"]);
    const auto names = featuresOf(json["names"]);
    const auto raised = raisedTileLabels(roads, names, deckReach(footprints), surfaceAt);
    expectFeatures(raised.transportation, json["raised"]["transportation"], "transportation");
    expectFeatures(raised.transportationName, json["raised"]["transportation_name"], "transportation_name");
    expectPolygons(stretchFootprints(raised.transportation), json["stretchFootprints"], "stretchFootprints");
}
