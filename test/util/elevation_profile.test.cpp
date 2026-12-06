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

namespace {
const std::vector<Point<double>> straightLine{{0, 0}, {1000, 0}, {2000, 0}};

ElevationRun run(std::vector<Point<double>> points, std::vector<double> heights, bool relative = false) {
    return {.points = std::move(points), .heights = std::move(heights), .relative = relative};
}

std::vector<double> xs(const ElevatedLine& line) {
    std::vector<double> out;
    for (const auto& p : line.vertices) out.push_back(p.x);
    return out;
}
} // namespace

TEST(ElevateLine, AddsTheRunAsVerticesAndInterpolatesBetweenThem) {
    const auto line = elevateLine(straightLine, {run({{200, 2}, {600, 0}, {1400, 0}, {1800, 1}}, {4, 30, 30, 4})});
    EXPECT_EQ(xs(line), (std::vector<double>{0, 200, 600, 1000, 1400, 1800, 2000}));
    EXPECT_EQ(line.heights, (std::vector<double>{0, 4, 30, 30, 30, 4, 0}));
    EXPECT_EQ(line.ground, (std::vector<float>{1, 0, 0, 0, 0, 0, 1}));
}

TEST(ElevateLine, LeavesTheLineOnTheGroundOutsideItsRunsAndOffLinePointsOut) {
    const auto line = elevateLine(straightLine, {run({{500, 0}, {1500, 500}}, {-8, -8})});
    EXPECT_EQ(xs(line), (std::vector<double>{0, 500, 1000, 2000}));
    EXPECT_EQ(line.heights, (std::vector<double>{0, -8, 0, 0}));
}

TEST(ElevateLine, APointOnAVertexTakesItOver) {
    const auto line = elevateLine(straightLine, {run({{0, 0}, {1000, 0}, {2000, 0}}, {0, 6, 0})});
    EXPECT_EQ(line.vertices.size(), 3u);
    EXPECT_EQ(line.heights, (std::vector<double>{0, 6, 0}));
}

TEST(ElevateLine, APointASliverFromAVertexTakesItOver) {
    const auto line = elevateLine(straightLine, {run({{3, 0}, {997, 0}}, {-9, -9}, true)});
    EXPECT_EQ(xs(line), (std::vector<double>{0, 1000, 2000}));
    EXPECT_EQ(line.heights, (std::vector<double>{-9, -9, 0}));
}

TEST(ElevateLine, APieceCutFromTheMiddleOfARunFollowsItsPath) {
    const auto line = elevateLine(straightLine, {run({{-500, 3}, {2500, 3}}, {-9, -21}, true)}, 8);
    EXPECT_EQ(line.vertices.size(), 3u);
    EXPECT_EQ(line.heights, (std::vector<double>{-11, -15, -19}));
    EXPECT_EQ(line.ground, (std::vector<float>{1, 1, 1}));
}

TEST(ElevateLine, DoesNotInterpolateAcrossTwoRuns) {
    const auto line = elevateLine(straightLine,
                                  {run({{100, 0}, {400, 0}}, {4, 4}), run({{1600, 0}, {1900, 0}}, {-6, -6}, true)});
    EXPECT_EQ(line.heights, (std::vector<double>{0, 4, 4, 0, -6, -6, 0}));
    EXPECT_EQ(line.ground, (std::vector<float>{1, 0, 0, 1, 1, 1, 1}));
}

TEST(SubdivideLine, CutsTheLineAtEachCellBoundary) {
    // 64 cells per side are 128 tile units each
    const auto line = subdivideLine({{100, 10}, {400, 10}}, 64);
    std::vector<double> x;
    for (const auto& p : line) x.push_back(p.x);
    EXPECT_EQ(x, (std::vector<double>{100, 128, 256, 384, 400}));

    const auto diagonal = subdivideLine({{0, 0}, {300, 150}}, 64);
    EXPECT_EQ(diagonal, (std::vector<Point<double>>{{0, 0}, {128, 64}, {256, 128}, {300, 150}}));
    EXPECT_EQ(subdivideLine({{0, 0}, {300, 150}}, 1), (std::vector<Point<double>>{{0, 0}, {300, 150}}));
}
