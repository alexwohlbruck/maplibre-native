#include <mln/test/util.hpp>

#include <mln/decks/deck_geometry.hpp>
#include <mln/decks/footprints.hpp>

#include <algorithm>

using namespace mln::decks;

namespace {

/// Whether a point lies inside a ring, by crossings.
bool inside(const mapbox::geometry::linear_ring<double>& ring, double x, double y) {
    bool in = false;
    for (std::size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
        const auto& a = ring[i];
        const auto& b = ring[j];
        if ((a.y > y) != (b.y > y) && x < (b.x - a.x) * (y - a.y) / (b.y - a.y) + a.x) in = !in;
    }
    return in;
}

mapbox::geometry::multi_polygon<double> footprint() {
    const DeckLine deck{.points = {mercator(-74, 40.7), mercator(-73.999, 40.7)}, .edges = {6, 4}};
    return deckFootprints(std::span(&deck, 1));
}

} // namespace

TEST(DeckFootprints, ReachesPastTheWidestEdgeAndBothEnds) {
    const auto footprints = footprint();
    const auto& ring = footprints[0][0];
    double minLat = 90, maxLat = -90, minLng = 180, maxLng = -180;
    for (const auto& p : ring) {
        minLat = std::min(minLat, p.y);
        maxLat = std::max(maxLat, p.y);
        minLng = std::min(minLng, p.x);
        maxLng = std::max(maxLng, p.x);
    }
    const auto metres = [](double deg) {
        return deg * 111320;
    };
    EXPECT_NEAR(metres(maxLat - 40.7), 8, 0.5);
    EXPECT_NEAR(metres(40.7 - minLat), 8, 0.5);
    EXPECT_LT(minLng, -74);
    EXPECT_GT(maxLng, -73.999);
}

TEST(DeckFootprints, HoldsAWayAlongTheDeckAndNotOneLeavingIt) {
    const auto footprints = footprint();
    const auto& ring = footprints[0][0];
    EXPECT_TRUE(inside(ring, -74, 40.7));
    EXPECT_TRUE(inside(ring, -73.999, 40.70001));
    EXPECT_FALSE(inside(ring, -73.999, 40.7003));
}

TEST(DeckFootprints, TakesChainsAndSkipsAShortOne) {
    const Chain deck{.points = {mercator(-74, 40.7), mercator(-73.999, 40.7)},
                     .layer = 1,
                     .width = 10,
                     .kind = WayKind::Road,
                     .zoom = std::nullopt,
                     .tile = std::nullopt,
                     .road = std::nullopt,
                     .grounded = {true, true},
                     .edges = {6, 4},
                     .sides = std::nullopt,
                     .caps = std::nullopt};
    Chain stub = deck;
    stub.points.resize(1);
    const Chain* chains[] = {&deck, &stub};
    const auto footprints = deckFootprints(chains);
    ASSERT_EQ(footprints.size(), 1u);
    EXPECT_EQ(footprints[0][0], footprint()[0][0]);
}
