#include <mln/test/util.hpp>

#include <mln/util/elevation_profile.hpp>

using namespace mln;
using namespace mln::util;

namespace {
const CanonicalTileID z0{0, 0, 0};
} // namespace

TEST(ElevationProfile, ParsesAbsoluteRun) {
    const auto runs = parseElevationProfile("0,0,30,450000000,0,30", z0);
    ASSERT_EQ(runs.size(), 1u);
    EXPECT_FALSE(runs[0].relative);
    ASSERT_EQ(runs[0].points.size(), 2u);
    EXPECT_DOUBLE_EQ(runs[0].points[0].x, 4096);
    EXPECT_NEAR(runs[0].points[0].y, 4096, 1e-9);
    EXPECT_DOUBLE_EQ(runs[0].points[1].x, 5120);
    EXPECT_NEAR(runs[0].points[1].y, 4096, 1e-9);
    EXPECT_EQ(runs[0].heights, (std::vector<double>{3, 3}));
}

TEST(ElevationProfile, ParsesRelativeRunWithDeltas) {
    const auto runs = parseElevationProfile("~0,0,-90,1000,0,-90", CanonicalTileID{16, 32768, 32768});
    ASSERT_EQ(runs.size(), 1u);
    EXPECT_TRUE(runs[0].relative);
    EXPECT_EQ(runs[0].heights, (std::vector<double>{-9, -9}));
    // 1e-4 degrees east at z16 is about 149 tile units
    EXPECT_NEAR(runs[0].points[1].x - runs[0].points[0].x, 1e-4 / 360 * 65536 * 8192, 1e-6);
}

TEST(ElevationProfile, SkipsMalformedRuns) {
    EXPECT_TRUE(parseElevationProfile("", z0).empty());
    EXPECT_TRUE(parseElevationProfile("1,2,3", z0).empty());
    EXPECT_TRUE(parseElevationProfile("1,2,3,4,5", z0).empty());
    EXPECT_TRUE(parseElevationProfile("0,0,a,1,1,1", z0).empty());
    EXPECT_EQ(parseElevationProfile("0,0,10,1,1,10;nope;~0,0,10,1,1,10", z0).size(), 2u);
}

TEST(ElevationProfile, NearestOnRunInterpolatesAlongTheNearestRun) {
    const std::vector<ElevationRun> runs{
        {.points = {{0, 0}, {100, 0}}, .heights = {0, 10}, .relative = false},
        {.points = {{0, 20}, {100, 20}}, .heights = {50, 50}, .relative = true},
    };
    const auto onFirst = nearestOnRun(runs, {50, 5}, 16);
    ASSERT_TRUE(onFirst);
    EXPECT_EQ(onFirst->run, 0u);
    EXPECT_DOUBLE_EQ(onFirst->height, 5);

    const auto onSecond = nearestOnRun(runs, {25, 15}, 16);
    ASSERT_TRUE(onSecond);
    EXPECT_EQ(onSecond->run, 1u);
    EXPECT_DOUBLE_EQ(onSecond->height, 50);

    EXPECT_FALSE(nearestOnRun(runs, {50, 40}, 16));
    EXPECT_FALSE(nearestOnRun({}, {0, 0}, 16));
}
