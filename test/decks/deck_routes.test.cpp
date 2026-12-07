#include <mln/decks/deck_geometry.hpp>
#include <mln/decks/deck_routes.hpp>
#include <mln/decks/deck_surface_index.hpp>
#include <mln/test/util.hpp>

#include <cmath>

using namespace mln;
using namespace mln::decks;

namespace {

/// A straight east-west line of points, `metres` apart in longitude at the equator.
std::vector<LatLng> eastward(std::initializer_list<double> metres) {
    std::vector<LatLng> out;
    for (const double m : metres) out.emplace_back(0, m / 111319.49079327357);
    return out;
}

/// One road deck, 10 m wide, along `points`, its surface `z` over ground 100 m, lifted `lift` per exaggeration.
std::shared_ptr<TilePieces> deckTile(const std::vector<decks::Point>& points,
                                     std::vector<double> z,
                                     std::vector<double> lift) {
    Chain chain{.points = points,
                .layer = 1,
                .width = 10,
                .kind = WayKind::Road,
                .zoom = std::nullopt,
                .tile = std::nullopt,
                .road = std::nullopt,
                .grounded = {false, false},
                .edges = {5, 5},
                .sides = std::nullopt,
                .caps = std::nullopt};
    DeckSurface surface{.points = points,
                        .z = std::move(z),
                        .d = along(points),
                        .width = 10,
                        .bounds = boundsOf(points, 6),
                        .bias = std::nullopt,
                        .low = std::nullopt,
                        .ground = std::vector<double>(points.size(), 100),
                        .lift = std::move(lift),
                        .kind = WayKind::Road,
                        .edges = std::nullopt,
                        .tops = std::nullopt,
                        .sidewalks = false,
                        .roofed = false};
    DeckMesh mesh{};
    mesh.origin = points.front();
    mesh.stands.push_back({.chain = std::move(chain), .surface = std::move(surface)});
    auto pieces = std::make_shared<TilePieces>();
    pieces->tile.pieces.push_back({.file = "a.brm", .mesh = std::move(mesh)});
    return pieces;
}

std::vector<decks::Point> mercatorOf(const std::vector<LatLng>& line) {
    std::vector<decks::Point> out;
    for (const auto& p : line) out.push_back(mercator(p.longitude(), p.latitude()));
    return out;
}

} // namespace

TEST(DeckRoutes, DistanceAlongMeasuresByTheGivenDistancesAndSearchesOnFromThePointBehind) {
    const auto line = eastward({0, 100, 200});
    const std::vector<double> distances = {1000, 1100, 1200};
    EXPECT_NEAR(distanceAlong(line, distances, 50 / 111319.49079327357, 0, 0), 1050, 1e-6);
    EXPECT_NEAR(distanceAlong(line, distances, 150 / 111319.49079327357, 0, 1000), 1150, 1e-6);
    // Searching on from the second segment, a point behind it lands at that segment's start
    EXPECT_NEAR(distanceAlong(line, distances, 50 / 111319.49079327357, 0, 1150), 1100, 1e-6);
}

TEST(DeckRoutes, ARouteLineMeasuresAndRidesOnlyWithDistancesAndSpans) {
    DeckRoute route{.line = eastward({0, 100}), .distances = {}, .offset = 2, .rides = {}};
    auto line = routeLineOf(route);
    EXPECT_EQ(line.points.size(), 2u);
    EXPECT_EQ(line.offset, 2);
    EXPECT_FALSE(line.measure);
    EXPECT_FALSE(line.rides);

    route.distances = {0, 100};
    route.rides = {{10, 20}};
    line = routeLineOf(route);
    ASSERT_TRUE(line.measure);
    ASSERT_TRUE(line.rides);
    EXPECT_NEAR(line.measure(25 / 111319.49079327357, 0, 0), 25, 1e-6);
    EXPECT_TRUE(line.rides(15));
    EXPECT_FALSE(line.rides(25));
}

TEST(DeckSurfaceIndex, StandsOnTheDeckDrawnHigherWithTheExaggeration) {
    const auto points = mercatorOf(eastward({0, 50, 100}));
    auto tile = deckTile(points, {100, 107, 100}, {100, 107, 100});
    const DeckSurfaceIndex flat({{.owner = tile, .mesh = &tile->tile.pieces[0].mesh}}, 1, 1);
    const DeckSurfaceIndex doubled({{.owner = tile, .mesh = &tile->tile.pieces[0].mesh}}, 2, 1);

    const auto mid = unmercator(points[1]);
    EXPECT_NEAR(*flat.surfaceAt(mid[0], mid[1]), 107, 1e-9);
    // Drawn at its true height over the exaggerated ground: z + (exaggeration - 1) * lift
    EXPECT_NEAR(*doubled.surfaceAt(mid[0], mid[1]), 214, 1e-9);
    EXPECT_NEAR(*flat.standOn(mid[0], mid[1], std::array{1.0, 0.0}), 107, 1e-9);
    EXPECT_FALSE(flat.standOn(mid[0], mid[1], std::array{0.0, 1.0}));
    EXPECT_FALSE(flat.surfaceAt(mid[0], mid[1] + 0.001));
    EXPECT_EQ(flat.stands().size(), 1u);
}

TEST(DeckSurfaceIndex, AnswersTheHighestOfTwoStackedDecks) {
    const auto points = mercatorOf(eastward({0, 50, 100}));
    auto low = deckTile(points, {100, 104, 100}, {100, 104, 100});
    auto high = deckTile(points, {100, 112, 100}, {100, 112, 100});
    const DeckSurfaceIndex index(
        {{.owner = low, .mesh = &low->tile.pieces[0].mesh}, {.owner = high, .mesh = &high->tile.pieces[0].mesh}}, 1, 1);
    const auto mid = unmercator(points[1]);
    EXPECT_NEAR(*index.surfaceAt(mid[0], mid[1]), 112, 1e-9);
}
