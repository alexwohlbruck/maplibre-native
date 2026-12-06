#include <mln/test/util.hpp>

#include <mln/shading/sun_light.hpp>

#include <cmath>

using namespace mln::shading;

namespace {

std::array<double, 3> apply(const Mat4& m, const std::array<double, 3>& p) {
    const double w = m[3] * p[0] + m[7] * p[1] + m[11] * p[2] + m[15];
    std::array<double, 3> out{};
    for (int r = 0; r < 3; r++) {
        out[r] = (m[r] * p[0] + m[4 + r] * p[1] + m[8 + r] * p[2] + m[12 + r]) / w;
    }
    return out;
}

} // namespace

TEST(SunLight, SteadyRegionCoversTheGroundAndHoldsStillWithinACell) {
    const double half = 3e-5;
    const auto a = steadyRegion(0.3, 0.4, half);
    EXPECT_GE(a.half, half);
    const double cell = a.half / 4.5;
    EXPECT_EQ(steadyRegion(a.x + cell * 0.4, a.y - cell * 0.4, half), a);
    for (const auto& [dx, dy] : {std::pair{0.49, 0.49}, std::pair{-0.49, 0.49}}) {
        const double x = a.x + dx * cell;
        const double y = a.y + dy * cell;
        EXPECT_LE(std::abs(x - a.x) + half, a.half);
        EXPECT_LE(std::abs(y - a.y) + half, a.half);
    }
}

TEST(SunLight, SteadyRegionMovesOnOnceThePointLeavesItsCell) {
    const auto a = steadyRegion(0.3, 0.4, 3e-5);
    EXPECT_NE(steadyRegion(0.3 + a.half, 0.4, 3e-5).x, a.x);
}

namespace {
SunView testView() {
    return {.region = steadyRegion(0.2945, 0.3759, 4e-5), .toward = {0.5, -0.5, -1}, .floor = 12, .ceiling = 400, .size = 2048};
}
} // namespace

TEST(SunLight, KeepsTheRegionsGroundAndWhatStandsOnItInsideTheClipBox) {
    const auto view = testView();
    const auto& region = view.region;
    const auto sun = sunLightMatrix(view);
    for (const auto& [dx, dy] : {std::pair{-1, -1}, std::pair{1, -1}, std::pair{-1, 1}, std::pair{1, 1}, std::pair{0, 0}}) {
        for (const double height : {-80.0, 12.0, 400.0}) {
            const auto p = apply(sun.light,
                                 {region.x + dx * region.half, region.y + dy * region.half, height * sun.perMetre});
            for (const double c : p) EXPECT_LE(std::abs(c), 1 + 1e-9);
        }
    }
}

TEST(SunLight, PutsWhatIsNearerTheSunAtASmallerDepth) {
    const auto view = testView();
    const auto sun = sunLightMatrix(view);
    const auto ground = apply(sun.light, {view.region.x, view.region.y, 12 * sun.perMetre});
    const auto roof = apply(sun.light, {view.region.x, view.region.y, 112 * sun.perMetre});
    EXPECT_LT(roof[2], ground[2]);
}

TEST(SunLight, APointAndThePlaceItsShadowFallsShareATexel) {
    const auto view = testView();
    const auto sun = sunLightMatrix(view);
    const auto top = apply(sun.light, {view.region.x, view.region.y, 100 * sun.perMetre});
    // 100 m down the light: 50 m east and 50 m south of where it started.
    const auto shadow = apply(sun.light, {view.region.x + 50 * sun.perMetre, view.region.y + 50 * sun.perMetre, 0});
    EXPECT_NEAR(shadow[0], top[0], 1e-9);
    EXPECT_NEAR(shadow[1], top[1], 1e-9);
}

TEST(SunLight, ATilesCornerLandsWhereTheTileIs) {
    const auto m = multiply(overheadMatrix({.x = 0.5, .y = 0.5, .half = 0.5}), tileToMercator(1, 1, 0, 0, perMetreAt(0.5)));
    const auto a = apply(m, {0, 0, 30});
    const auto b = apply(m, {8192, 8192, 0});
    EXPECT_DOUBLE_EQ(a[0], 0);
    EXPECT_DOUBLE_EQ(a[1], -1);
    EXPECT_DOUBLE_EQ(a[2], 0);
    EXPECT_DOUBLE_EQ(b[0], 1);
    EXPECT_DOUBLE_EQ(b[1], 0);
    EXPECT_DOUBLE_EQ(b[2], 0);
}

TEST(SunLight, TheUnitSquareSpansTheRegion) {
    const Region region{.x = 0.25, .y = 0.75, .half = 0.125};
    const auto a = apply(regionQuad(region), {0, 0, 0});
    const auto b = apply(regionQuad(region), {1, 1, 0});
    EXPECT_DOUBLE_EQ(a[0], 0.125);
    EXPECT_DOUBLE_EQ(a[1], 0.625);
    EXPECT_DOUBLE_EQ(b[0], 0.375);
    EXPECT_DOUBLE_EQ(b[1], 0.875);
}
