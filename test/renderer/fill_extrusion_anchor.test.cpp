#include <mln/test/util.hpp>

#include <mln/renderer/buckets/fill_extrusion_anchor.hpp>
#include <mln/util/constants.hpp>

using namespace mln;
using namespace mln::fill_extrusion;

// The cases of the web fork's fill_extrusion_anchor.test.ts

namespace {

GeometryCollection box(int16_t west, int16_t north, int16_t east, int16_t south) {
    return {{{west, north}, {east, north}, {east, south}, {west, south}, {west, north}}};
}

constexpr auto extent = static_cast<int16_t>(util::EXTENT);

} // namespace

TEST(FillExtrusionAnchor, AnchorsInsideTheTileAtTheCentreOfItsBoundsWithItsReach) {
    // Half extents 100 and 20: reaches of 8 * 2^4 = 128 and 8 * 2^2 = 32
    EXPECT_EQ((Point<int16_t>{1000 + 4, 496 + 2}), terrainAnchor(box(900, 480, 1100, 520), false));
}

TEST(FillExtrusionAnchor, LeavesABuildingToTheTileHoldingTheCentreOfItsBounds) {
    EXPECT_FALSE(terrainAnchor(box(-300, 100, 100, 200), false));
    EXPECT_FALSE(terrainAnchor(box(extent - 100, 100, extent + 300, 200), false));
}

TEST(FillExtrusionAnchor, AnchorsAPieceCutByATileEdgeOnTheEdge) {
    const auto here = terrainAnchor(box(-100, 1000, 300, 1200), false);
    // The same building as the tile to the west sees it
    const auto there = terrainAnchor(box(extent - 100, 1000, extent + 300, 1200), false);
    ASSERT_TRUE(here);
    EXPECT_FALSE(there);
    EXPECT_EQ(0, here->x);
    // Midway along the 200 units the edge cuts, reaching 8 * 2^4 = 128 either way
    EXPECT_EQ(1096 + 4, here->y);
}

TEST(FillExtrusionAnchor, AnchorsAPieceCutByTwoEdgesOnTheirCorner) {
    EXPECT_EQ((Point<int16_t>{0, 0}), terrainAnchor(box(-100, -100, 300, 300), false));
}

TEST(FillExtrusionAnchor, AnchorsAtOnePointWhenTheLayerStandsAtItsCentre) {
    EXPECT_EQ((Point<int16_t>{1000, 496}), terrainAnchor(box(900, 480, 1100, 520), true));
    EXPECT_EQ((Point<int16_t>{0, 1096}), terrainAnchor(box(-100, 1000, 300, 1200), true));
}

namespace {
float slope(double x, double y) {
    return static_cast<float>(x + 2 * y);
}
} // namespace

TEST(FillExtrusionAnchor, ElevationIsTheGroundAtTheAnchorWithinAGridCell) {
    EXPECT_EQ((std::array<float, 2>{1000 + 2 * 496, 1000 + 2 * 496}), anchorElevation(1000, 496, slope));
}

TEST(FillExtrusionAnchor, ElevationIsTheLowestAndHighestGroundOverTheReach) {
    // Reaches of 128 and 32 around (1000, 496): lowest at the north-west corner, highest at the south-east
    EXPECT_EQ((std::array<float, 2>{1000 - 128 + 2 * (496 - 32), 1000 + 128 + 2 * (496 + 32)}),
              anchorElevation(1004, 498, slope));
}
