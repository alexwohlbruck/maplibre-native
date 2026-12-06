#include <mln/test/float_elevation.hpp>
#include <mln/test/util.hpp>

#include <mln/terrain/footprint_carve.hpp>

#include <algorithm>
#include <cmath>

using namespace mln::terrain;
using mln::CanonicalTileID;
using mln::test::FloatElevation;

namespace {

// About a metre in mercator units at New York's latitude
constexpr double M = 1 / 30400000.0;
constexpr double originX = 0.2944;
constexpr double originY = 0.3761;

Point at(double east, double north = 0) {
    return {originX + east * M, originY - north * M};
}

// A cut running east, falling from 10 m to 5 m over 40 m between walls 12 m high; mercator y runs south, so its left
// is south
Footprint eastCut() {
    return footprint({at(0), at(20), at(40)}, {10, 7.5, 5}, {{{12, 12, 12}, {12, 12, 12}}}, {3, 2}, {3.5, 2.5}, {6, 5});
}

// The z17 tile a point lies in, about 230 m across here
CanonicalTileID tileOf(const Point& p) {
    constexpr uint8_t z = 17;
    const double n = std::exp2(z);
    return {z, static_cast<uint32_t>(std::floor(p[0] * n)), static_cast<uint32_t>(std::floor(p[1] * n))};
}

// A flat 64-pixel tile at 20 m
FloatElevation flatTile() {
    return {64, 2, [](int32_t, int32_t) {
                return 20.0;
            }};
}

} // namespace

TEST(FootprintCarve, IsTheFloorAlongTheLineBetweenItsPoints) {
    const auto cut = eastCut();
    EXPECT_NEAR(*carvedAt(cut, at(10)), 8.75, 5e-3);
    EXPECT_NEAR(*carvedAt(cut, at(30, 1)), 6.25, 5e-3);
}

TEST(FootprintCarve, ReachesEachSideOnlyAsFarAsThatSideDoes) {
    const auto cut = eastCut();
    EXPECT_NEAR(*carvedAt(cut, at(10, -2.9)), 8.75, 5e-3);
    EXPECT_EQ(*carvedAt(cut, at(10, 2.4)), 12);
    EXPECT_FALSE(carvedAt(cut, at(10, 5.5)));
}

TEST(FootprintCarve, BanksUpFromEachWallsShoulder) {
    EXPECT_NEAR(*carvedAt(eastCut(), at(10, 3.5)), 13, 5e-3);
}

TEST(FootprintCarve, StopsSquareAtItsEnds) {
    const auto cut = eastCut();
    EXPECT_FALSE(carvedAt(cut, at(-0.5)));
    EXPECT_FALSE(carvedAt(cut, at(40.5)));
}

TEST(FootprintCarve, StaysSquareAtItsStartHoweverWideItReachesRoundABend) {
    const auto wide = footprint(
        {at(0), at(3), at(6, 3)}, {10, 10, 10}, {{{10, 10, 10}, {10, 10, 10}}}, {2, 2}, {2, 2}, {12, 12});
    EXPECT_FALSE(carvedAt(wide, at(-3)));
}

TEST(FootprintCarve, LowersTheGroundUnderTheCutToItsFloorAndLeavesTheRest) {
    auto tile = flatTile();
    const auto cut = footprint({at(0), at(40)}, {10, 10}, {{{10, 10}, {10, 10}}}, {4, 4}, {4, 4}, {4, 4});
    EXPECT_TRUE(carveTile(tile, tileOf(at(20)), std::span(&cut, 1)));
    EXPECT_EQ(*std::ranges::min_element(tile.data), 10);
    EXPECT_LT(std::ranges::count(tile.data, 10.0f), static_cast<long>(tile.data.size() / 4));
}

TEST(FootprintCarve, FillsTheGroundUpToAFillsFloorAndNeverLowersIt) {
    auto tile = flatTile();
    const auto over = footprint({at(0), at(40)}, {25, 25}, {{{25, 25}, {25, 25}}}, {4, 4}, {4, 4}, {6, 6}, true);
    EXPECT_TRUE(carveTile(tile, tileOf(at(20)), std::span(&over, 1)));
    EXPECT_EQ(*std::ranges::max_element(tile.data), 25);
    EXPECT_EQ(*std::ranges::min_element(tile.data), 20);
}

TEST(FootprintCarve, NeverRaisesTheGround) {
    auto tile = flatTile();
    const auto high = footprint({at(0), at(40)}, {30, 30}, {{{30, 30}, {30, 30}}}, {4, 4}, {4, 4}, {4, 4});
    EXPECT_FALSE(carveTile(tile, tileOf(at(20)), std::span(&high, 1)));
    EXPECT_TRUE(std::ranges::all_of(tile.data, [](float h) { return h == 20; }));
}

TEST(FootprintCarve, TileUnderFindsTheTilesAnAreaFallsInAtAnyZoom) {
    const std::vector<Bounds> area{{.minX = 0.30, .minY = 0.40, .maxX = 0.31, .maxY = 0.41}};
    EXPECT_TRUE(tileUnder({0, 0, 0}, area));
    EXPECT_TRUE(tileUnder({2, 1, 1}, area));
    EXPECT_TRUE(tileUnder({4, 4, 6}, area));
}

TEST(FootprintCarve, TileUnderLeavesTilesElsewhereAlone) {
    const std::vector<Bounds> area{{.minX = 0.30, .minY = 0.40, .maxX = 0.31, .maxY = 0.41}};
    EXPECT_FALSE(tileUnder({2, 2, 1}, area));
    EXPECT_FALSE(tileUnder({4, 5, 6}, area));
    EXPECT_FALSE(tileUnder({4, 4, 6}, {}));
}
