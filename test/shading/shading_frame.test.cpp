#include <mln/test/util.hpp>

#include <mln/shading/shading_frame.hpp>

using namespace mln;
using namespace mln::shading;

TEST(ShadingFrame, GroundEffectsRampInOverTheZoomsPastTheFirst) {
    ShadingOptions options;
    options.minZoom = 14;
    options.fadeZoom = 2;
    EXPECT_EQ(groundOpacity(options, 14), 0);
    EXPECT_EQ(groundOpacity(options, 15), 0.5);
    EXPECT_EQ(groundOpacity(options, 17), 1);
}

TEST(ShadingFrame, VisibilityEasesInOverItsPitchRamp) {
    ShadingOptions options;
    EXPECT_EQ(visibility(options, 0), 1);
    options.visibilityPitchRamp = {{2, 8}};
    EXPECT_EQ(visibility(options, 0), 0);
    EXPECT_EQ(visibility(options, 5), 0.5);
    EXPECT_EQ(visibility(options, 40), 1);
    options.visibility = 0;
    EXPECT_EQ(visibility(options, 40), 0);
}

TEST(ShadingFrame, OcclusionIsThinnerLookingStraightDown) {
    ShadingOptions options;
    EXPECT_EQ(occlusionPitchFade(options, 0), options.topDownOpacity);
    EXPECT_EQ(occlusionPitchFade(options, options.topDownPitch), 1);
}

TEST(ShadingFrame, OcclusionRadiusGrowsWithZoomAndCapsAtAFifthOfTheView) {
    ShadingOptions options;
    const double y = 0.376;
    const double low = occlusionRadius(options, options.minZoom, y, 400, 800, 2);
    const double high = occlusionRadius(options, options.maxZoom, y, 400, 800, 2);
    // In pixels: aoRadiusMin at minZoom, and aoRadiusMax at maxZoom
    EXPECT_NEAR(low * 512 * std::exp2(options.minZoom) * perMetreAt(y) * 2, options.aoRadiusMin, 1e-9);
    EXPECT_NEAR(high * 512 * std::exp2(options.maxZoom) * perMetreAt(y) * 2, options.aoRadiusMax, 1e-9);
    const double capped = occlusionRadius(options, options.maxZoom, y, 100, 100, 1);
    EXPECT_NEAR(capped * 512 * std::exp2(options.maxZoom) * perMetreAt(y), 20, 1e-9);
}

TEST(ShadingFrame, OverheadHoldsStillWithinHalfAZoom) {
    const auto a = overhead(16.1, 0.3, 0.4);
    const auto b = overhead(16.4, 0.3, 0.4);
    EXPECT_EQ(a.region, b.region);
    EXPECT_EQ(a.zoom, 16);
    EXPECT_NE(overhead(16.6, 0.3, 0.4).region, a.region);
}

TEST(ShadingFrame, BlurReadsTheMipWhereTheSigmaIsTwoToFourTexels) {
    EXPECT_EQ(blurLevel(1), 0);
    EXPECT_EQ(blurLevel(4), 1);
    EXPECT_EQ(blurLevel(17), 3);
    EXPECT_EQ(blurLevel(1000), 4);
}

TEST(ShadingFrame, SunRegionReachesNoFurtherThanShadowsAreCast) {
    const double c = 0.3;
    const double far = 1;
    const auto region = sunRegion(c, c, {{{c - far, c - far}, {c + far, c - far}, {c + far, c + far}, {c - far, c + far}}}, 16);
    const double reach = 2500 * perMetreAt(c);
    EXPECT_LE(region.half, reach * 2);
    EXPECT_GE(region.half, reach / std::sqrt(2.0));
}

TEST(ShadingFrame, WallsAreMeasuredOnTheZ14GridAtEveryZoom) {
    // A z16 tile is a quarter of its z14 tile's side, so a tile unit spans a quarter of the metres
    const auto z14 = wallGrid(14, 4823, 6160);
    const auto z16 = wallGrid(16, 4823 * 4 + 3, 6160 * 4 + 1);
    EXPECT_NEAR(z16.unitMetres * 4, z14.unitMetres, 1e-9);
    EXPECT_EQ(z16.origin[0], 3 * 8192);
    EXPECT_EQ(z16.origin[1], 8192);
    EXPECT_EQ(z14.origin[0], 0);
    // A z14 tile at 40.7° spans about 1.85 km
    EXPECT_NEAR(z14.unitMetres * 8192, 1855, 10);
}

TEST(ShadingFrame, AZoomCurveChangesOnlyOnTilesItsStopsReachInto) {
    EXPECT_TRUE(changesOverTileZoom(14, {14, 14.4}));
    EXPECT_FALSE(changesOverTileZoom(13, {14, 14.4}));
    EXPECT_TRUE(changesOverTileZoom(13.5, {14, 14.4}));
    EXPECT_FALSE(changesOverTileZoom(15, {14, 14.4}));
    EXPECT_FALSE(changesOverTileZoom(16, {14, 14.4}));
    EXPECT_TRUE(changesOverTileZoom(16, {}));
}
