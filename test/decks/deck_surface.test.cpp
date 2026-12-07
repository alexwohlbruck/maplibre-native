#include "deck_surface_fixture.hpp"

#include <mln/decks/deck_surface.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>

using namespace mln::decks;
using namespace mln::decks::fixture;

namespace {

// About a metre in mercator units at Charlotte's latitude.
constexpr double M = 1 / 32780000.0;
constexpr double y0 = 0.4012;

std::vector<Point> line(std::initializer_list<double> xs) {
    std::vector<Point> out;
    for (const double x : xs) out.push_back({0.2789 + x * M, y0});
    return out;
}

/// A line parallel to `line`, `metres` to the side the mesh calls left.
std::vector<Point> offset(double metres, std::initializer_list<double> xs) {
    auto out = line(xs);
    for (auto& p : out) p[1] += metres * M;
    return out;
}

std::vector<Point> at(std::initializer_list<std::array<double, 2>> xy) {
    std::vector<Point> out;
    for (const auto& [x, y] : xy) out.push_back({0.2789 + x * M, y0 + y * M});
    return out;
}

DeckSurface surface(const std::vector<Point>& points, double height, double width) {
    const auto dense = densify(points, 6);
    return {.points = dense,
            .z = std::vector<double>(dense.size(), height),
            .d = along(dense),
            .width = width,
            .bounds = std::nullopt,
            .bias = std::nullopt,
            .low = std::nullopt,
            .ground = std::nullopt,
            .lift = std::nullopt,
            .kind = std::nullopt,
            .edges = std::nullopt,
            .tops = std::nullopt,
            .sidewalks = false,
            .roofed = false};
}

std::vector<const DeckSurface*> pointers(const std::vector<DeckSurface>& decks) {
    std::vector<const DeckSurface*> out;
    for (const auto& deck : decks) out.push_back(&deck);
    return out;
}

OwnDeck laid(const std::vector<std::vector<Point>>& lines,
             const std::vector<std::vector<Point>>& rings,
             const std::vector<const DeckSurface*>& decks,
             OwnDeckOptions options = {}) {
    return onOwnDeck(lines, rings, decks, surfaceIndex(decks), options);
}

std::string fixed(const std::optional<double>& v) {
    if (!v) return "null";
    char text[32];
    std::snprintf(text, sizeof text, "%.2f", *v);
    return text;
}

/// The distinct heights paint is laid at, in first-seen order, the same whichever order the decks are listed in.
std::vector<std::string> levels(const std::vector<std::vector<Point>>& lines,
                                const std::vector<DeckSurface>& decks,
                                bool across = false,
                                const std::vector<std::vector<Point>>& rings = {}) {
    std::vector<std::vector<std::string>> orders;
    auto order = pointers(decks);
    for (int pass = 0; pass < 2; pass++) {
        std::vector<std::vector<Point>> dense;
        for (const auto& l : lines) dense.push_back(densify(l, 3));
        const auto result = laid(dense, rings, order, {.across = across});
        auto& seen = orders.emplace_back();
        for (const auto* group : {&result.lines, &result.rings}) {
            for (const auto& l : *group) {
                for (const auto& v : l) {
                    if (std::find(seen.begin(), seen.end(), fixed(v)) == seen.end()) seen.push_back(fixed(v));
                }
            }
        }
        std::reverse(order.begin(), order.end());
    }
    EXPECT_EQ(orders[0], orders[1]);
    return orders[0];
}

using Levels = std::vector<std::string>;

const DeckSurface fdr = surface(line({0, 200}), 8, 20);
const DeckSurface bridge = surface(at({{100, -60}, {100, 60}}), 16, 30);

} // namespace

TEST(DeckSurface, TheLowerRoadKeepsItsPaintUnderTheDeckThatCrossesIt) {
    EXPECT_EQ(levels({offset(6, {0, 200})}, {fdr, bridge}), Levels{"8.00"});
}

TEST(DeckSurface, TheUpperDeckKeepsItsPaintOverTheRoadBeneath) {
    EXPECT_EQ(levels({at({{112, -60}, {112, 60}})}, {fdr, bridge}), Levels{"16.00"});
}

TEST(DeckSurface, AStopLineAcrossTheLowerRoadStaysOnItDrawnOrFilled) {
    EXPECT_EQ(levels({at({{100, -4}, {100, 4}})}, {fdr, bridge}, true), Levels{"8.00"});
    EXPECT_EQ(levels({}, {fdr, bridge}, true, {at({{99.8, -4}, {99.8, 4}, {100.2, 4}, {100.2, -4}, {99.8, -4}})}),
              Levels{"8.00"});
}

TEST(DeckSurface, AShortPieceOfLaneStaysOnItsRoadUnderAShallowCrossing) {
    const DeckSurface shallow = surface(
        at({{100 - 60 * std::cos(0.35), -60 * std::sin(0.35)}, {100 + 60 * std::cos(0.35), 60 * std::sin(0.35)}}),
        16,
        20);
    EXPECT_EQ(levels({offset(6, {90, 110})}, {fdr, shallow}), Levels{"8.00"});
}

TEST(DeckSurface, ARouteMostlyOverTheBridgeStaysOnTheRoadWhereItPassesUnder) {
    const auto route = at({{100, 60}, {100, 15}, {80, 0}, {150, 0}});
    const std::vector<DeckSurface> decks{fdr, bridge};
    const auto z = laid({densify(route, 3)}, {}, pointers(decks), {.centred = true}).lines[0];
    std::set<std::optional<double>> under(z.end() - 14, z.end());
    EXPECT_EQ(under, (std::set<std::optional<double>>{8.0}));
}

TEST(DeckSurface, ARouteTurningOntoAClimbingRampFollowsTheRampUpWithoutAStep) {
    const double turn = 0.07;
    const auto ramp = densify(at({{200, 0}, {200 + 200 * std::cos(turn), 200 * std::sin(turn)}}), 6);
    const auto d = along(ramp);
    DeckSurface climbing = surface(ramp, 0, 10);
    climbing.points = ramp;
    climbing.d = d;
    climbing.z.clear();
    for (const double v : d) climbing.z.push_back(8 + (8 * v) / d.back());
    const std::vector<DeckSurface> decks{surface(line({-600, 600}), 8, 20), climbing};
    auto points = line({-600, 200});
    points.push_back(ramp.back());
    const auto z = laid({densify(points, 3)}, {}, pointers(decks), {.centred = true}).lines[0];
    double step = 0;
    for (std::size_t i = 1; i < z.size(); i++) step = std::max(step, std::abs(*z[i] - *z[i - 1]));
    EXPECT_LT(step, 0.5);
    EXPECT_NEAR(*z.back(), 16, 0.5);
}

TEST(DeckSurface, AWideTwinDeckOverlappingARoadDoesNotTakeItsPaint) {
    EXPECT_EQ(levels({offset(3, {0, 200})}, {surface(offset(-10, {0, 200}), 13, 31), surface(line({0, 200}), 9, 12)}),
              Levels{"9.00"});
}

TEST(DeckSurface, PaintOnOneOfTwoStackedDecksStaysOnItsOwnLevel) {
    const DeckSurface upper = surface(line({100, 300}), 16, 20);
    EXPECT_EQ(levels({offset(3, {0, 190})}, {fdr, upper}), Levels{"8.00"});
    EXPECT_EQ(levels({offset(3, {110, 300})}, {fdr, upper}), Levels{"16.00"});
}

TEST(DeckSurface, PaintLeadingInFromAJoinedDeckKeepsToItsLevelAheadOfTheDeckThatWinsIt) {
    const DeckSurface joined = surface(offset(0, {-40, 0}), 8, 12);
    const DeckSurface stacked = surface(offset(6, {-40, -10}), 16, 12);
    EXPECT_EQ(levels({offset(6, {-38, 200})}, {fdr, joined, stacked}), Levels{"8.00"});
}

TEST(DeckSurface, APointBesideADeckReadsAsOnTheSideTheMeshCallsLeft) {
    const Beside left = beside(line({0, 100}), offset(6, {50})[0]);
    EXPECT_TRUE(left.left);
    EXPECT_TRUE(left.alongside);
    EXPECT_FALSE(beside(line({0, 100}), offset(-6, {50})[0]).left);
    EXPECT_FALSE(beside(line({0, 100}), line({130})[0]).alongside);
}

TEST(DeckSurface, ALongSpanIsSampledOftenEnoughToFollowTheGroundUnderIt) {
    const auto points = densify(line({0, 100}), 6);
    EXPECT_EQ(points.size(), 18u);
    const auto d = along(points);
    for (std::size_t i = 1; i < d.size(); i++) EXPECT_LE(d[i] - d[i - 1], 6.01);
}

namespace {

Chain chain(const std::vector<Point>& points) {
    return {.points = points,
            .layer = 1,
            .width = 10,
            .kind = WayKind::Road,
            .zoom = std::nullopt,
            .tile = std::nullopt,
            .road = std::nullopt,
            .grounded = {true, true},
            .edges = {5, 5},
            .sides = std::nullopt,
            .caps = std::nullopt};
}

Stand standingDeck() {
    const Chain deck = chain(line({0, 50, 100}));
    DeckSurface s = surface(deck.points, 0, 11);
    s.points = deck.points;
    s.z = {100, 107, 100};
    s.d = along(deck.points);
    s.bounds = boundsOf(deck.points, 6);
    s.ground = std::vector<double>{100, 100, 100};
    return {.chain = deck, .surface = s};
}

} // namespace

TEST(DeckSurface, AnObjectOnADeckStandsAtItsSurfaceOneOffItOnTheGround) {
    const Stand deck = standingDeck();
    const std::array decks{indexStand(deck)};
    const auto on = standing(decks, line({50})[0]);
    ASSERT_TRUE(on);
    EXPECT_EQ(on->z, 107);
    EXPECT_EQ(on->height, 7);
    EXPECT_EQ(on->lift, 107);
    EXPECT_FALSE(standing(decks, offset(9, {50})[0]));
}

TEST(DeckSurface, ADeckBakedWithLiftsReportsTheGroundItRisesWith) {
    Stand deck = standingDeck();
    deck.surface.lift = std::vector<double>{100, 102, 100};
    const std::array decks{indexStand(deck)};
    EXPECT_EQ(standing(decks, line({50})[0])->lift, 102);
}

TEST(DeckSurface, AWireStandsOnADeckItRunsWithNotOneItPassesUnder) {
    const Stand deck = standingDeck();
    const std::array decks{indexStand(deck)};
    EXPECT_EQ(standing(decks, line({50})[0], std::array{1.0, 0.0})->z, 107);
    EXPECT_FALSE(standing(decks, line({50})[0], std::array{0.0, 1.0}));
}

namespace {

UnderWay way(double half, double reach) {
    return {.points = line({0, 100}), .half = half, .bounds = boundsOf(line({0, 100}), reach)};
}

} // namespace

TEST(DeckSurface, ALampBesideARoadUnderADeckIsTheRoadsOneOverTheRoadIsTheDecks) {
    const std::array road{way(5, 5 + underSlack)};
    EXPECT_TRUE(underWay(road, offset(6.5, {50})[0]));
    EXPECT_FALSE(underWay(road, offset(2, {50})[0]));
    EXPECT_FALSE(underWay(road, offset(5 + underSlack + 1, {50})[0]));
}

TEST(DeckSurface, AWireRunningWithARoadUnderADeckIsTheRoadsOneCrossingItIsNot) {
    const std::array road{way(5, 5 + underSlack)};
    EXPECT_TRUE(underWay(road, offset(1, {50})[0], std::array{1.0, 0.0}));
    EXPECT_FALSE(underWay(road, offset(1, {50})[0], std::array{0.0, 1.0}));
}

TEST(DeckSurface, AWireRunsWithTheTrackItHangsOver) {
    const std::array track{way(1, 3)};
    EXPECT_TRUE(runsWith(track, offset(0.5, {50})[0], {1, 0}, 1));
    EXPECT_FALSE(runsWith(track, offset(4, {50})[0], {1, 0}, 1));
}

TEST(DeckSurface, UnmercatorInvertsMercator) {
    const auto [lng, lat] = unmercator(mercator(-73.9969, 40.7061));
    EXPECT_NEAR(lng, -73.9969, 5e-10);
    EXPECT_NEAR(lat, 40.7061, 5e-10);
}

TEST(DeckSurface, TopZReadsTheDrawnTopOverAPointAndNothingOffIt) {
    const Point a{0.25, 0.4};
    const double scale = 1 / metresPerUnit(a[1]);
    const DeckSurface deck = testSurface({a, Point{a[0] + 100 * scale, a[1]}}, {10, 14});
    EXPECT_NEAR(*topZ(deck, 1, {a[0] + 50 * scale, a[1] + 3 * scale}), 12, 1e-9);
    EXPECT_FALSE(topZ(deck, 1, {a[0] + 50 * scale, a[1] + 7 * scale}));
}

namespace {

std::optional<std::array<double, 2>> readAlong(const mln::JSValue& v) {
    if (v.IsNull()) return std::nullopt;
    return std::array{v[0].GetDouble(), v[1].GetDouble()};
}

void expectHit(const std::optional<Hit>& hit, const mln::JSValue& expected) {
    ASSERT_EQ(hit.has_value(), !expected.IsNull());
    if (!hit) return;
    EXPECT_EQ(hit->deck, expected[0].GetUint64());
    EXPECT_TRUE(close(hit->distance, expected[1].GetDouble())) << hit->distance << " " << expected[1].GetDouble();
    EXPECT_TRUE(close(hit->z, expected[2].GetDouble())) << hit->z << " " << expected[2].GetDouble();
    EXPECT_EQ(hit->segment, expected[3].GetUint64());
    EXPECT_TRUE(close(hit->t, expected[4].GetDouble())) << hit->t << " " << expected[4].GetDouble();
}

void expectHeights(const std::vector<std::vector<std::optional<double>>>& z, const mln::JSValue& expected) {
    ASSERT_EQ(z.size(), expected.Size());
    for (rapidjson::SizeType l = 0; l < expected.Size(); l++) {
        ASSERT_EQ(z[l].size(), expected[l].Size());
        for (rapidjson::SizeType i = 0; i < expected[l].Size(); i++) {
            ASSERT_EQ(z[l][i].has_value(), !expected[l][i].IsNull()) << l << ":" << i;
            if (z[l][i]) EXPECT_TRUE(close(*z[l][i], expected[l][i].GetDouble())) << l << ":" << i;
        }
    }
}

} // namespace

TEST(DeckSurface, MatchesTheWebOverAGridOfPointsAndCrossingDecks) {
    const mln::JSDocument golden = readGolden("deck_surface.json");
    std::vector<DeckSurface> surfaces;
    for (const auto& s : golden["surfaces"].GetArray()) surfaces.push_back(readSurface(s));
    std::vector<Stand> stands;
    for (const auto& s : golden["stands"].GetArray())
        stands.push_back({.chain = readChain(s["chain"]), .surface = readSurface(s["surface"])});
    std::vector<IndexedStand> indexed;
    for (const auto& s : stands) indexed.push_back(indexStand(s));
    std::vector<UnderWay> ways;
    for (const auto& w : golden["ways"].GetArray())
        ways.push_back(
            {.points = readPoints(w["points"]), .half = w["half"].GetDouble(), .bounds = readBounds(w["bounds"])});
    const auto grid = readPoints(golden["grid"]);

    for (const auto& run : golden["standing"].GetArray()) {
        const auto direction = readAlong(run["along"]);
        for (std::size_t i = 0; i < grid.size(); i++) {
            const auto& expected = run["results"][static_cast<rapidjson::SizeType>(i)];
            const auto on = standing(indexed, grid[i], direction);
            ASSERT_EQ(on.has_value(), !expected.IsNull()) << i;
            if (!on) continue;
            EXPECT_TRUE(close(on->z, expected["z"].GetDouble())) << i;
            EXPECT_TRUE(close(on->height, expected["height"].GetDouble())) << i;
            EXPECT_TRUE(close(on->lift, expected["lift"].GetDouble())) << i;
        }
    }
    for (const auto& run : golden["underWay"].GetArray()) {
        const auto direction = readAlong(run["along"]);
        for (std::size_t i = 0; i < grid.size(); i++) {
            EXPECT_EQ(underWay(ways, grid[i], direction), run["results"][static_cast<rapidjson::SizeType>(i)].GetBool())
                << i;
        }
    }
    for (std::size_t i = 0; i < grid.size(); i++) {
        EXPECT_EQ(runsWith(ways, grid[i], {1, 0}, 1), golden["runsWith"][static_cast<rapidjson::SizeType>(i)].GetBool())
            << i;
    }

    const auto& own = golden["onOwnDeck"];
    std::vector<std::vector<Point>> lines, rings;
    for (const auto& l : own["lines"].GetArray()) lines.push_back(readPoints(l));
    for (const auto& r : own["rings"].GetArray()) rings.push_back(readPoints(r));
    const auto decks = pointers(surfaces);
    const SurfaceIndex index = surfaceIndex(decks);
    for (const auto& expected : own["results"].GetArray()) {
        const auto& o = expected["options"];
        const OwnDeckOptions options{.across = o.HasMember("across") && o["across"].GetBool(),
                                     .centred = o.HasMember("centred") && o["centred"].GetBool()};
        SCOPED_TRACE(std::to_string(options.across) + std::to_string(options.centred));
        const OwnDeck result = onOwnDeck(lines, rings, decks, index, options);
        expectHeights(result.lines, expected["lines"]);
        expectHeights(result.rings, expected["rings"]);
        for (const auto& [mine, theirs] : {std::pair{&result.under.lines, &expected["under"]["lines"]},
                                           std::pair{&result.under.rings, &expected["under"]["rings"]}}) {
            ASSERT_EQ(mine->size(), theirs->Size());
            for (rapidjson::SizeType l = 0; l < theirs->Size(); l++) {
                ASSERT_EQ((*mine)[l].size(), (*theirs)[l].Size());
                for (rapidjson::SizeType i = 0; i < (*theirs)[l].Size(); i++) expectHit((*mine)[l][i], (*theirs)[l][i]);
            }
        }
    }
}
