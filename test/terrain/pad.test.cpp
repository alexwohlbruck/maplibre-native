#include <mln/test/float_elevation.hpp>
#include <mln/test/util.hpp>

#include <mln/terrain/pad.hpp>

#include <cmath>
#include <numeric>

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

// A 40 m square, its corner at the origin
std::vector<Point> square() {
    return {at(0), at(40), at(40, 40), at(0, 40)};
}

// A z16 tile is about 460 m across here, 3.6 m a pixel at 128 pixels
constexpr uint8_t z = 16;

CanonicalTileID tileOf(const Point& p) {
    const double n = std::exp2(z);
    return {z, static_cast<uint32_t>(std::floor(p[0] * n)), static_cast<uint32_t>(std::floor(p[1] * n))};
}

std::array<int32_t, 2> pixel(const CanonicalTileID& id, const Point& p) {
    const double n = std::exp2(z);
    return {static_cast<int32_t>(std::round((p[0] * n - id.x) * 128)),
            static_cast<int32_t>(std::round((p[1] * n - id.y) * 128))};
}

// A 128-pixel tile sloping 0.2 m a pixel eastward
FloatElevation slopingTile() {
    return {128, 2, [](int32_t x, int32_t) {
                return 20 + x * 0.2;
            }};
}

double heightAt(const FloatElevation& tile, const CanonicalTileID& id, const Point& p) {
    const auto [x, y] = pixel(id, p);
    return tile.get(x, y);
}

} // namespace

TEST(Pad, IsThePadsHeightInsideItAndJustPastItsOutline) {
    const auto venue = pad(square(), 10, 2);
    EXPECT_EQ(paddedAt(venue, at(20, 20), 14), 10);
    EXPECT_EQ(paddedAt(venue, at(41.5, 20), 14), 10);
}

TEST(Pad, BanksBackToTheGroundBeyondTheMarginUpOrDown) {
    const auto venue = pad(square(), 10, 2);
    EXPECT_NEAR(paddedAt(venue, at(52, 20), 20), 14, 5e-3);
    EXPECT_NEAR(paddedAt(venue, at(52, 20), 5), 6, 5e-3);
    EXPECT_EQ(paddedAt(venue, at(52, 20), 11), 11);
}

TEST(Pad, LeavesTheGroundAlonePastItsReach) {
    EXPECT_EQ(paddedAt(pad(square(), 10, 2), at(150, 20), 50), 50);
}

TEST(Pad, HeightSitsLowInTheGroundSampledIgnoringAStrayPitAndGaps) {
    std::vector<double> ground{-40};
    for (int i = 0; i < 19; i++) ground.push_back(10 + i);
    ground.push_back(std::nan(""));
    EXPECT_EQ(padHeight(ground), 12);
}

TEST(Pad, HeightIsNoneWithNothingSampled) {
    EXPECT_FALSE(padHeight({std::nan("")}));
}

TEST(Pad, SamplesKeepToTheInsideOfTheOutline) {
    const auto samples = padSamples({at(0), at(40), at(0, 40)});
    EXPECT_GT(samples.size(), 50u);
    for (const auto& [x, y] : samples) EXPECT_LE((x - originX) / M + (originY - y) / M, 40 + 1e-6);
}

TEST(Pad, LevelsTheGroundUnderAVenueToOneHeightWhateverTheSlope) {
    auto tile = slopingTile();
    const auto id = tileOf(at(20, 20));
    const auto venue = pad(square(), 15);
    EXPECT_TRUE(carvePads(tile, id, std::span(&venue, 1)));
    for (const auto& p : {at(1, 1), at(20, 20), at(39, 39), at(39, 1)}) EXPECT_EQ(heightAt(tile, id, p), 15);
}

TEST(Pad, MeetsTheNaturalGroundAgainPastItsReach) {
    auto tile = slopingTile();
    const auto id = tileOf(at(20, 20));
    const double before = heightAt(tile, id, at(150, 20));
    const auto venue = pad(square(), 15);
    carvePads(tile, id, std::span(&venue, 1));
    EXPECT_EQ(heightAt(tile, id, at(150, 20)), before);
}

TEST(Pad, ChangesNothingWhereTheGroundIsAlreadyAtItsHeight) {
    FloatElevation tile{128, 2, [](int32_t, int32_t) {
                            return 15.0;
                        }};
    const auto venue = pad(square(), 15);
    EXPECT_FALSE(carvePads(tile, tileOf(at(20, 20)), std::span(&venue, 1)));
}

TEST(Pad, KeepsEachOfTwoTouchingVenuesFlat) {
    auto tile = slopingTile();
    const auto id = tileOf(at(20, 20));
    const std::vector<Pad> venues{pad(square(), 15), pad({at(40), at(80), at(80, 40), at(40, 40)}, 25)};
    carvePads(tile, id, venues);
    EXPECT_EQ(heightAt(tile, id, at(30, 20)), 15);
    EXPECT_EQ(heightAt(tile, id, at(50, 20)), 25);
}

TEST(Pad, LeavesATileTooCoarseToLevelAlone) {
    auto tile = slopingTile();
    const CanonicalTileID coarse{
        10, static_cast<uint32_t>(std::floor(originX * 1024)), static_cast<uint32_t>(std::floor(originY * 1024))};
    const auto venue = pad(square(), 15);
    EXPECT_FALSE(carvePads(tile, coarse, std::span(&venue, 1)));
}

TEST(Pad, LeavesATileItDoesNotReachAlone) {
    auto tile = slopingTile();
    const auto venue = pad(square(), 15);
    EXPECT_FALSE(carvePads(tile, tileOf(at(5000, 5000)), std::span(&venue, 1)));
}
