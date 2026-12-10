#include <mln/test/util.hpp>
#include <mln/test/stub_file_source.hpp>
#include <mln/test/map_adapter.hpp>

#include <mln/gfx/backend_scope.hpp>
#include <mln/gfx/context.hpp>
#include <mln/gfx/headless_frontend.hpp>
#include <mln/gfx/rendering_stats.hpp>
#include <mln/map/camera.hpp>
#include <mln/map/map_options.hpp>
#include <mln/style/style.hpp>
#include <mln/util/run_loop.hpp>

using namespace mln;

namespace {

// One 60 m tower on a white ground, its shadow thrown east
constexpr auto shadingStyle = R"({
  "version": 8,
  "sources": {
    "buildings": {"type": "geojson", "maxzoom": 14, "data": {"type": "Feature", "properties": {},
      "geometry": {"type": "Polygon", "coordinates": [[[-74.0112, 40.7073], [-74.0108, 40.7073],
        [-74.0108, 40.7077], [-74.0112, 40.7077], [-74.0112, 40.7073]]]}}}
  },
  "layers": [
    {"id": "background", "type": "background", "paint": {"background-color": "#ffffff"}},
    {"id": "buildings", "type": "fill-extrusion", "source": "buildings",
     "paint": {"fill-extrusion-color": "#cccccc", "fill-extrusion-height": 60, "fill-extrusion-cast-shadows": true}}
  ]
})";

constexpr uint32_t size = 256;

struct Fixture {
    util::RunLoop loop;
    std::shared_ptr<StubFileSource> fileSource = std::make_shared<StubFileSource>(ResourceOptions::Default(),
                                                                                  ClientOptions());
    HeadlessFrontend frontend{{size, size}, 1};
    MapAdapter map{frontend,
                   MapObserver::nullObserver(),
                   fileSource,
                   MapOptions().withMapMode(MapMode::Static).withSize(frontend.getSize())};

    Fixture() {
        map.getStyle().loadJSON(shadingStyle);
        map.jumpTo(CameraOptions().withCenter(LatLng{40.7075, -74.0110}).withZoom(17).withPitch(0));
    }

    HeadlessFrontend::RenderResult render() {
        HeadlessFrontend::RenderResult result;
        for (int i = 0; i < 3; ++i) {
            loop.runOnce();
            result = frontend.render(map);
        }
        return result;
    }

    // The darkness of the ground a little east of the tower, where its shadow falls
    int groundDarkness(const PremultipliedImage& image) const {
        const uint32_t x = size / 2 + 100;
        const uint32_t y = size / 2;
        return 255 - image.data.get()[(y * size + x) * 4];
    }
};

ShadingOptions eastward() {
    ShadingOptions options;
    options.groundOcclusion = false;
    options.shadowOffset = {1, 0};
    options.heightScale = 1;
    options.shadowAlpha = 0.5f;
    return options;
}

} // namespace

TEST(Shading, CastsTheShadowOfACastingLayerOnTheGround) {
    Fixture fixture;
    const auto plain = fixture.render();
    EXPECT_EQ(fixture.groundDarkness(plain.image), 0);
    EXPECT_EQ(plain.stats.numShadingMapsDrawn, 0);

    fixture.map.setShading(eastward());
    const auto shaded = fixture.render();
    EXPECT_GT(fixture.groundDarkness(shaded.image), 80);
    EXPECT_GT(shaded.stats.numShadingMapsDrawn, 0);
    EXPECT_EQ(fixture.map.getShading(), eastward());

    fixture.map.setShading(std::nullopt);
    EXPECT_EQ(fixture.groundDarkness(fixture.render().image), 0);
}

TEST(Shading, DrawsTheMapsAgainOnlyWhenWhatTheyShowChanges) {
    Fixture fixture;
    fixture.map.setShading(eastward());
    const auto first = fixture.render().stats.numShadingMapsDrawn;
    EXPECT_GT(first, 0);
    // A camera move within the maps' steady regions draws nothing again
    fixture.map.jumpTo(CameraOptions().withCenter(LatLng{40.70751, -74.01101}));
    EXPECT_EQ(fixture.render().stats.numShadingMapsDrawn, first);
    // A sun moved draws the sun's map again
    auto moved = eastward();
    moved.shadowOffset = {0, 1};
    fixture.map.setShading(moved);
    EXPECT_GT(fixture.render().stats.numShadingMapsDrawn, first);
}

TEST(Shading, ShadesNothingBelowItsFirstZoomOrWithNothingVisible) {
    Fixture fixture;
    auto options = eastward();
    options.minZoom = 18;
    fixture.map.setShading(options);
    auto result = fixture.render();
    EXPECT_EQ(fixture.groundDarkness(result.image), 0);
    EXPECT_EQ(result.stats.numShadingMapsDrawn, 0);

    options = eastward();
    options.visibility = 0;
    fixture.map.setShading(options);
    result = fixture.render();
    EXPECT_EQ(fixture.groundDarkness(result.image), 0);
    EXPECT_EQ(result.stats.numShadingMapsDrawn, 0);
}

TEST(Shading, ContinuousKeepsOcclusionAndLightsPairedAcrossMoves) {
    util::RunLoop loop;
    auto fileSource = std::make_shared<StubFileSource>(ResourceOptions::Default(), ClientOptions());
    HeadlessFrontend frontend{{size, size}, 1};
    MapAdapter map{frontend,
                   MapObserver::nullObserver(),
                   fileSource,
                   MapOptions().withMapMode(MapMode::Continuous).withSize(frontend.getSize())};
    map.getStyle().loadJSON(shadingStyle);
    map.jumpTo(CameraOptions().withCenter(LatLng{40.7075, -74.0110}).withZoom(17).withPitch(0));

    auto options = eastward();
    options.groundOcclusion = true;
    options.aoIntensity = 0.5f;
    options.sunShadows = false;
    options.lightIntensity = 0.8f;
    FacadeOptions facades;
    facades.night = 1.0f;
    facades.litScale = 1.0f;
    options.facades = facades;
    map.setShading(options);

    auto stats = [&] {
        gfx::BackendScope scope{*frontend.getBackend()};
        return frontend.getBackend()->getContext().renderingStats();
    };
    auto stepFrame = [&] {
        loop.runOnce();
        frontend.renderOnce(map);
        return stats().numShadingMapsDrawn;
    };
    // Initial frames load the geojson source and bake both occlusion and lights together.
    int initialMaps = 0;
    for (int i = 0; i < 8 && initialMaps == 0; ++i) {
        initialMaps = stepFrame();
    }
    EXPECT_GE(initialMaps, 2);
    EXPECT_EQ(initialMaps % 2, 0);

    // Panning across steadyRegion boundaries in Continuous mode must always bake occlusion
    // and lights as a matched pair (never odd count = one updated without the other).
    for (int step = 1; step <= 6; ++step) {
        map.jumpTo(CameraOptions().withCenter(LatLng{40.7075 + step * 0.0025, -74.0110}).withZoom(17));
        const int after = stepFrame();
        EXPECT_EQ(after % 2, 0);
    }
}
