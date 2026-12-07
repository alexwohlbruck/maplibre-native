#include <mln/test/float_elevation.hpp>
#include <mln/test/util.hpp>

#include <mln/decks/beds.hpp>
#include <mln/decks/deck_geometry.hpp>
#include <mln/util/io.hpp>
#include <mln/util/rapidjson.hpp>

#include <cmath>
#include <map>
#include <numbers>

using namespace mln::decks;
using mln::CanonicalTileID;
using mln::JSDocument;
using mln::JSValue;
using mln::test::FloatElevation;

namespace {

Chain chain(const std::vector<Point>& points, std::array<bool, 2> grounded, std::array<double, 2> edges) {
    return {.points = points,
            .layer = 1,
            .width = 8,
            .kind = WayKind::Road,
            .zoom = std::nullopt,
            .tile = std::nullopt,
            .road = std::nullopt,
            .grounded = grounded,
            .edges = edges,
            .sides = std::nullopt,
            .caps = std::nullopt};
}

DeckSurface surface(const std::vector<Point>& points,
                    std::vector<double> z,
                    std::vector<double> d,
                    double width,
                    std::optional<std::vector<double>> ground = std::nullopt) {
    return {.points = points,
            .z = std::move(z),
            .d = std::move(d),
            .width = width,
            .bounds = std::nullopt,
            .bias = std::nullopt,
            .low = std::nullopt,
            .ground = std::move(ground),
            .lift = std::nullopt,
            .kind = std::nullopt,
            .edges = std::nullopt,
            .tops = std::nullopt,
            .sidewalks = false,
            .roofed = false};
}

std::vector<Bed> bedsOfOne(const Stand& stand, const NaturalGround& natural) {
    const Stand* stands[] = {&stand};
    return bedsOf(stands, natural);
}

// A deck running east whose east end, 3 m over flat ground at 100 m, meets a road on the ground.
struct EastDeck {
    Point end = mercator(-80.8, 35.06);
    double metre = 1 / metresPerUnit(end[1]);
    Point at(double east, double north = 0) const { return {end[0] + east * metre, end[1] - north * metre}; }
    std::vector<Point> points{at(-60), at(-30), at(0)};
    Stand stand{chain(points, {false, true}, {4, 4}), surface(points, {109, 106, 103}, {0, 30, 60}, 8)};
    std::vector<Bed> beds = bedsOfOne(stand, [](const Point&) { return 100.0; });

    static constexpr int32_t dim = 256;
    static constexpr uint8_t z = 17;
    CanonicalTileID tile{z,
                         static_cast<uint32_t>(std::floor(end[0] * std::exp2(z))),
                         static_cast<uint32_t>(std::floor(end[1] * std::exp2(z)))};

    std::array<int32_t, 2> pixel(const Point& p) const {
        const auto round = [](double v) {
            return static_cast<int32_t>(std::floor(v + 0.5));
        };
        return {round((p[0] * std::exp2(z) - tile.x) * dim), round((p[1] * std::exp2(z) - tile.y) * dim)};
    }

    std::vector<float> carved(const std::vector<Bed>& all) const {
        FloatElevation flat(dim, 2, [](int32_t, int32_t) { return 100.0; });
        bedTile(flat, tile, beds[0].bounds, all);
        return flat.data;
    }
};

} // namespace

TEST(DeckBeds, CarvesALevelRoadOutFromTheDeckEndAndCarvingAgainChangesNothing) {
    const EastDeck deck;
    ASSERT_EQ(deck.beds.size(), 1u);
    FloatElevation tile(EastDeck::dim, 2, [](int32_t, int32_t) { return 100.0; });
    EXPECT_TRUE(bedTile(tile, deck.tile, deck.beds[0].bounds, deck.beds));
    const auto height = [&](const Point& p) {
        const auto [x, y] = deck.pixel(p);
        return tile.get(x, y);
    };
    EXPECT_NEAR(height(deck.at(10)), 103 - 10 * bedReach.grade, 0.05);
    EXPECT_NEAR(height(deck.at(10, 4)), height(deck.at(10)), 0.05);
    EXPECT_NEAR(height(deck.at(10, -4)), height(deck.at(10)), 0.05);
    const auto once = tile.data;
    EXPECT_FALSE(bedTile(tile, deck.tile, deck.beds[0].bounds, deck.beds));
    EXPECT_EQ(tile.data, once);
}

TEST(DeckBeds, ATileIsCarvedTheSameWhicheverOtherBedsAreInView) {
    const EastDeck deck;
    const Bed& first = deck.beds[0];
    // One bed crossing the first at an angle, whose banks reach into its pixels, and one a kilometre off.
    Bed crossing = first;
    crossing.key = "crossing";
    crossing.at = deck.at(20, -30);
    crossing.out = {1 / std::numbers::sqrt2, -1 / std::numbers::sqrt2};
    for (auto& h : crossing.profile) h += 2;
    crossing.footprint = footprintOf(crossing);
    Bed far = first;
    far.key = "far";
    far.at = deck.at(1000, 1000);
    far.footprint = footprintOf(far);

    EXPECT_EQ(deck.carved({first, far}), deck.carved(deck.beds));
    EXPECT_NE(deck.carved({first, crossing}), deck.carved(deck.beds));
    EXPECT_EQ(deck.carved({first, crossing, far}), deck.carved({first, crossing}));
}

TEST(DeckBeds, LaysNoBedAtAnEndATileCutMidSpan) {
    const EastDeck deck;
    const Stand cut{deck.stand.chain,
                    surface(deck.points, {80, 78, 76}, {0, 30, 60}, 8, std::vector<double>{-1, -1, -1})};
    EXPECT_TRUE(bedsOfOne(cut, [](const Point&) { return -1.0; }).empty());
    const Stand grounded{deck.stand.chain,
                         surface(deck.points, {109, 106, 103}, {0, 30, 60}, 8, std::vector<double>{100, 100, 103})};
    EXPECT_EQ(bedsOfOne(grounded, [](const Point&) { return 100.0; }).size(), 1u);
}

TEST(DeckBeds, LeavesOutABedWhoseGroundHasNotLoaded) {
    const EastDeck deck;
    EXPECT_TRUE(bedsOfOne(deck.stand, [](const Point&) { return std::optional<double>(); }).empty());
}

namespace {

std::vector<double> numbers(const JSValue& array) {
    std::vector<double> out;
    for (const auto& value : array.GetArray()) out.push_back(value.GetDouble());
    return out;
}

std::vector<Point> points(const JSValue& array) {
    std::vector<Point> out;
    for (const auto& p : array.GetArray()) out.push_back({p[0].GetDouble(), p[1].GetDouble()});
    return out;
}

void expectClose(double actual, double expected, const std::string& what) {
    EXPECT_NEAR(actual, expected, std::max(1e-12, std::abs(expected) * 1e-6)) << what;
}

} // namespace

// test/fixtures/parchment/decks/beds.json is the web's bedsOf and bedTile (scripts/parchment/deck-ground-goldens.ts)
// on a road deck over sloping ground: its beds, and every pixel the two carvings changed.
TEST(DeckBeds, MatchesTheWeb) {
    JSDocument json;
    json.Parse<rapidjson::kParseFullPrecisionFlag>(
        mln::util::read_file("test/fixtures/parchment/decks/beds.json").c_str());
    ASSERT_FALSE(json.HasParseError());
    const auto& t = json["tile"];
    const CanonicalTileID id(static_cast<uint8_t>(t["z"].GetInt()), t["x"].GetUint(), t["y"].GetUint());
    const int32_t dim = json["dim"].GetInt();
    const int32_t border = json["border"].GetInt();
    const double n = std::exp2(id.z);
    const auto ground = [](double px, double py) {
        return 100 + 0.35 * (px - 32) - 0.05 * py;
    };
    const auto natural = [&](const Point& p) -> std::optional<double> {
        return ground((p[0] * n - id.x) * dim, (p[1] * n - id.y) * dim);
    };
    const auto& c = json["stand"]["chain"];
    const auto& s = json["stand"]["surface"];
    const auto line = points(c["points"]);
    const Stand stand{chain(line,
                            {c["grounded"][0].GetBool(), c["grounded"][1].GetBool()},
                            {c["edges"][0].GetDouble(), c["edges"][1].GetDouble()}),
                      surface(line, numbers(s["z"]), numbers(s["d"]), s["width"].GetDouble())};
    const auto beds = std::make_shared<const std::vector<Bed>>(bedsOfOne(stand, natural));

    const auto& expectedBeds = json["beds"].GetArray();
    ASSERT_EQ(beds->size(), expectedBeds.Size());
    for (std::size_t i = 0; i < beds->size(); i++) {
        const auto& bed = (*beds)[i];
        const auto& expected = expectedBeds[static_cast<rapidjson::SizeType>(i)];
        EXPECT_EQ(bed.key, expected["key"].GetString());
        const auto profile = numbers(expected["profile"]);
        ASSERT_EQ(bed.profile.size(), profile.size());
        for (std::size_t k = 0; k < profile.size(); k++) expectClose(bed.profile[k], profile[k], "profile");
        expectClose(bed.half, expected["half"].GetDouble(), "half");
        const auto& b = expected["bounds"];
        expectClose(bed.bounds.minX, b["minX"].GetDouble(), "minX");
        expectClose(bed.bounds.minY, b["minY"].GetDouble(), "minY");
        expectClose(bed.bounds.maxX, b["maxX"].GetDouble(), "maxX");
        expectClose(bed.bounds.maxY, b["maxY"].GetDouble(), "maxY");
    }

    FloatElevation tile(dim, border, [&](int32_t x, int32_t y) { return ground(x, y); });
    const auto before = tile.data;
    const auto& changed = json["changed"].GetArray();
    for (std::size_t i = 0; i < beds->size(); i++) {
        const auto carving = bedCarving(beds, i);
        EXPECT_EQ(carving->bounds.minX, (*beds)[i].bounds.minX);
        EXPECT_EQ(carving->carve(tile, id), changed[static_cast<rapidjson::SizeType>(i)].GetBool());
    }

    std::map<std::pair<int32_t, int32_t>, double> expected;
    for (const auto& pixel : json["pixels"].GetArray()) {
        expected[{pixel[0].GetInt(), pixel[1].GetInt()}] = pixel[2].GetDouble();
    }
    std::size_t moved = 0;
    for (int32_t y = -border; y < dim + border; y++) {
        for (int32_t x = -border; x < dim + border; x++) {
            const auto i = tile.index(x, y);
            const auto found = expected.find({x, y});
            if (tile.data[i] == before[i]) {
                EXPECT_EQ(found, expected.end()) << "pixel " << x << ", " << y << " left alone";
                continue;
            }
            moved++;
            ASSERT_NE(found, expected.end()) << "pixel " << x << ", " << y << " changed";
            EXPECT_NEAR(tile.data[i], found->second, 1e-3) << "pixel " << x << ", " << y;
        }
    }
    EXPECT_EQ(moved, expected.size());
}
