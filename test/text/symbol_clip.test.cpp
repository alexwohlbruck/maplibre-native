#include <mln/test/util.hpp>

#include <mln/gfx/headless_frontend.hpp>
#include <mln/map/camera.hpp>
#include <mln/map/map_options.hpp>
#include <mln/map/transform.hpp>
#include <mln/renderer/update_parameters.hpp>
#include <mln/style/image.hpp>
#include <mln/style/layer.hpp>
#include <mln/style/light_impl.hpp>
#include <mln/style/source.hpp>
#include <mln/test/map_adapter.hpp>
#include <mln/test/stub_file_source.hpp>
#include <mln/text/placement.hpp>
#include <mln/text/symbol_clip.hpp>
#include <mln/util/constants.hpp>
#include <mln/util/run_loop.hpp>

using namespace mln;

namespace {

LinearRing<double> ring(std::initializer_list<Point<double>> points) {
    return LinearRing<double>(points);
}

// The north-west quarter of tile 1/1/0, with a hole in its middle
const Polygon<double> area{
    ring({{0, 85.0511}, {90, 85.0511}, {90, 66.5133}, {0, 66.5133}, {0, 85.0511}}),
    ring({{40, 80}, {50, 80}, {50, 78}, {40, 78}, {40, 80}}),
};
const CanonicalTileID tile{1, 1, 0};

std::vector<Point<double>> at(std::initializer_list<Point<double>> fractions) {
    std::vector<Point<double>> points;
    for (const auto& p : fractions) points.emplace_back(util::EXTENT * p.x, util::EXTENT * p.y);
    return points;
}

} // namespace

TEST(SymbolClip, HoldsThePointsInsideTheAreaAndNoneOutsideIt) {
    const auto clipped = SymbolClip({"names"}, area).tester({"names"}, tile);
    ASSERT_TRUE(clipped);
    EXPECT_TRUE(clipped(at({{0.125, 0.125}})));
    EXPECT_FALSE(clipped(at({{0.75, 0.125}})));
    EXPECT_FALSE(clipped(at({{0.125, 0.75}})));
}

TEST(SymbolClip, LeavesAHoleUnclipped) {
    const auto clipped = SymbolClip({"names"}, area).tester({"names"}, tile);
    EXPECT_FALSE(clipped(at({{0.25, 0.255}})));
}

TEST(SymbolClip, HoldsALineOnlyWhereAllOfItLiesInOnePolygon) {
    const auto clipped = SymbolClip({"names"}, area).tester({"names"}, tile);
    EXPECT_TRUE(clipped(at({{0.05, 0.05}, {0.1, 0.1}, {0.15, 0.05}})));
    EXPECT_FALSE(clipped(at({{0.05, 0.05}, {0.75, 0.05}}))); // one end outside
    EXPECT_FALSE(clipped(at({{0.2, 0.255}, {0.3, 0.255}}))); // across the hole
}

TEST(SymbolClip, DoesNotHoldALineRunningIntoTheNextPolygon) {
    const MultiPolygon<double> halves{
        {ring({{0, 85.0511}, {45, 85.0511}, {45, 66.5133}, {0, 66.5133}, {0, 85.0511}})},
        {ring({{45, 85.0511}, {90, 85.0511}, {90, 66.5133}, {45, 66.5133}, {45, 85.0511}})},
    };
    const auto clipped = SymbolClip({"names"}, halves).tester({"names"}, tile);
    EXPECT_TRUE(clipped(at({{0.1, 0.1}, {0.2, 0.1}})));
    EXPECT_FALSE(clipped(at({{0.2, 0.1}, {0.3, 0.1}})));
}

TEST(SymbolClip, NamingOneLayerOfASharedBucketClipsIt) {
    EXPECT_TRUE(SymbolClip({"names"}, area).tester({"labels", "names"}, tile));
}

TEST(SymbolClip, NoTesterForALayerItDoesNotNameOrATileItDoesNotReach) {
    const SymbolClip clip({"names"}, area);
    EXPECT_FALSE(clip.tester({"places"}, tile));
    EXPECT_FALSE(clip.tester({"names"}, {1, 0, 1}));
}

TEST(SymbolClip, ClipsNothingForOtherGeometry) {
    EXPECT_TRUE(SymbolClip({"names"}, LineString<double>{{0, 80}, {10, 80}}).getPolygons().empty());
}

namespace {
const std::string sourceLayer;
const std::string bucket;
RefIndexedSubfeature key(uint16_t group) {
    return {0, sourceLayer, bucket, 0, 0, group};
}
} // namespace

TEST(CollisionGroups, OneUnfilteredGroupByDefault) {
    CollisionGroups groups(true);
    const auto& group = groups.get("a", "x");
    EXPECT_EQ(group.first, 0);
    EXPECT_FALSE(group.second);
}

TEST(CollisionGroups, IsolatesALayerFromEveryOtherLayer) {
    CollisionGroups groups(true, std::make_shared<std::set<std::string>>(std::set<std::string>{"dots"}));
    const auto dots = groups.get("a", "dots");
    const auto labels = groups.get("a", "labels");
    EXPECT_NE(dots.first, 0);
    EXPECT_TRUE((*dots.second)(key(dots.first)));
    EXPECT_FALSE((*dots.second)(key(0)));
    EXPECT_EQ(labels.first, 0);
    EXPECT_TRUE((*labels.second)(key(0)));
    EXPECT_FALSE((*labels.second)(key(dots.first)));
}

TEST(CollisionGroups, EachIsolatedLayerIsAGroupOfItsOwn) {
    CollisionGroups groups(true, std::make_shared<std::set<std::string>>(std::set<std::string>{"dots", "pins"}));
    const auto dots = groups.get("a", "dots").first;
    EXPECT_NE(dots, groups.get("a", "pins").first);
    EXPECT_EQ(dots, groups.get("b", "dots").first);
}

TEST(CollisionGroups, KeepsPerSourceGroupsWhenCrossSourceCollisionsAreOff) {
    CollisionGroups groups(false, std::make_shared<std::set<std::string>>(std::set<std::string>{"dots"}));
    EXPECT_EQ(groups.get("a", "x").first, groups.get("a", "y").first);
    EXPECT_NE(groups.get("a", "x").first, groups.get("b", "x").first);
    EXPECT_NE(groups.get("a", "dots").first, groups.get("a", "x").first);
}

TEST(PlacementInterval, FloorsRecencyAndHonorsZeroOverride) {
    using namespace std::chrono_literals;
    const TimePoint t0 = Clock::now();
    Transform transform;
    transform.resize({256, 256});
    transform.jumpTo(CameraOptions().withZoom(14.0));
    auto params = std::make_shared<UpdateParameters>(UpdateParameters{
        .styleLoaded = true,
        .mode = MapMode::Continuous,
        .pixelRatio = 1.0f,
        .debugOptions = MapDebugOptions::NoDebug,
        .timePoint = t0,
        .transformState = transform.getState(),
        .glyphURL = "",
        .fontFaces = nullptr,
        .spriteLoaded = true,
        .transitionOptions = style::TransitionOptions(100ms),
        .light = makeMutable<style::Light::Impl>(),
        .terrain = std::nullopt,
        .images = makeMutable<std::vector<Immutable<style::Image::Impl>>>(),
        .sources = makeMutable<std::vector<Immutable<style::Source::Impl>>>(),
        .layers = makeMutable<std::vector<Immutable<style::Layer::Impl>>>(),
        .globalState = nullptr,
        .annotationManager = mapbox::base::WeakPtr<AnnotationManager>(),
        .fileSource = nullptr,
        .prefetchZoomDelta = 0,
        .stillImageRequest = false,
        .crossSourceCollisions = true,
    });

    PlacementController controller;
    controller.setPlacement(Placement::create(params, controller.getPlacement()));

    // Default update period at rest is 300 ms (Native floors getUpdatePeriod at 300 ms).
    EXPECT_TRUE(controller.placementIsRecent(t0 + 200ms, 14.0f));
    EXPECT_FALSE(controller.placementIsRecent(t0 + 350ms, 14.0f));

    // A 1000 ms floor holds placement back past 300 ms, until 1000 ms has elapsed.
    EXPECT_TRUE(controller.placementIsRecent(t0 + 350ms, 14.0f, std::nullopt, 1, Duration(1000ms)));
    EXPECT_TRUE(controller.placementIsRecent(t0 + 999ms, 14.0f, std::nullopt, 1, Duration(1000ms)));
    EXPECT_FALSE(controller.placementIsRecent(t0 + 1000ms, 14.0f, std::nullopt, 1, Duration(1000ms)));

    // Moving stretch (2x = 600 ms) combines with floor by taking the larger window.
    EXPECT_TRUE(controller.placementIsRecent(t0 + 500ms, 14.0f, std::nullopt, 2, Duration(400ms)));
    EXPECT_FALSE(controller.placementIsRecent(t0 + 600ms, 14.0f, std::nullopt, 2, Duration(400ms)));

    // Zero period override (forced immediate placement) bypasses the floor.
    EXPECT_FALSE(controller.placementIsRecent(t0 + 10ms, 14.0f, Duration::zero(), 1, Duration(1000ms)));
}

TEST(PlacementInterval, MapPropertyNormalizesNonPositiveValues) {
    using namespace std::chrono_literals;
    util::RunLoop loop;
    HeadlessFrontend frontend({64, 64}, 1.0f);
    MapObserver observer;
    auto fileSource = std::make_shared<StubFileSource>(ResourceOptions::Default(), ClientOptions());
    MapAdapter map(frontend, observer, fileSource, MapOptions().withSize(frontend.getSize()));

    EXPECT_FALSE(map.getPlacementInterval().has_value());
    map.setPlacementInterval(Duration(1000ms));
    ASSERT_TRUE(map.getPlacementInterval().has_value());
    EXPECT_EQ(*map.getPlacementInterval(), Duration(1000ms));
    map.setPlacementInterval(Duration::zero());
    EXPECT_FALSE(map.getPlacementInterval().has_value());
    map.setPlacementInterval(Duration(-50ms));
    EXPECT_FALSE(map.getPlacementInterval().has_value());
}
