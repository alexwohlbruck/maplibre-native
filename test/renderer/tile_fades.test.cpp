#include <mln/test/util.hpp>

#include <mln/test/stub_file_source.hpp>
#include <mln/test/map_adapter.hpp>

#include <mln/gfx/backend_scope.hpp>
#include <mln/gfx/headless_frontend.hpp>
#include <mln/map/camera.hpp>
#include <mln/map/map_options.hpp>
#include <mln/renderer/tile_fades.hpp>
#include <mln/style/style.hpp>
#include <mln/util/image.hpp>
#include <mln/util/run_loop.hpp>

#include <thread>

using namespace mln;
using namespace std::chrono_literals;

namespace {

const OverscaledTileID tile{16, 100, 200};
const TimePoint start{1000ms};

float factorAt(TileFades& fades, TimePoint now, bool standsIn = false) {
    fades.beginFrame(now);
    return fades.factor(tile, 400ms, [&] { return standsIn; });
}

} // namespace

TEST(TileFades, ATileArrivingOverNothingFadesInOverTheDuration) {
    TileFades fades;
    EXPECT_EQ(0.0f, factorAt(fades, start));
    EXPECT_TRUE(fades.isFading());
    EXPECT_FLOAT_EQ(0.5f, factorAt(fades, start + 200ms));
    EXPECT_FLOAT_EQ(0.5f, fades.lastFactor(tile));
    EXPECT_EQ(1.0f, factorAt(fades, start + 400ms));
    EXPECT_FALSE(fades.isFading());
}

TEST(TileFades, ATileThatIsStoodInForDoesNotFade) {
    TileFades fades;
    EXPECT_EQ(1.0f, factorAt(fades, start, true));
    EXPECT_FALSE(fades.isFading());
}

TEST(TileFades, TheStandInIsDecidedOnceAndForgottenAfterThreeSecondsUndrawn) {
    TileFades fades;
    factorAt(fades, start);
    EXPECT_EQ(1.0f, factorAt(fades, start + 1000ms, true));
    fades.beginFrame(start + 5000ms);
    EXPECT_EQ(1.0f, fades.lastFactor(tile));
    EXPECT_EQ(0.0f, factorAt(fades, start + 5000ms));
}

TEST(TileFades, ALoadedParentOrChildStandsIn) {
    EXPECT_TRUE(isStoodInFor({17, 200, 400}, {{16, 100, 200}}));
    EXPECT_TRUE(isStoodInFor({17, 200, 400}, {{13, 12, 25}}));
    EXPECT_FALSE(isStoodInFor({17, 200, 400}, {{12, 6, 12}}));
    EXPECT_TRUE(isStoodInFor({16, 100, 200}, {{17, 201, 401}}));
    EXPECT_FALSE(isStoodInFor({16, 100, 200}, {{16, 100, 200}, {16, 101, 200}, {17, 202, 400}}));
}

namespace {

// A green fill over the whole view, on white, in a map that renders continuously.
struct FadingFill {
    util::RunLoop loop;
    std::shared_ptr<StubFileSource> fileSource = std::make_shared<StubFileSource>(ResourceOptions::Default(),
                                                                                  ClientOptions());
    HeadlessFrontend frontend{
        {64, 64}, 1, gfx::HeadlessBackend::SwapBehaviour::NoFlush, gfx::ContextMode::Unique, std::nullopt, false};
    MapAdapter map{frontend,
                   MapObserver::nullObserver(),
                   fileSource,
                   MapOptions().withMapMode(MapMode::Continuous).withSize(frontend.getSize())};

    explicit FadingFill(const std::string& metadata) {
        map.getStyle().loadJSON(R"JSON({
          "version": 8,
          "sources": {"area": {"type": "geojson", "data": {"type": "Polygon",
            "coordinates": [[[-1, -1], [1, -1], [1, 1], [-1, 1], [-1, -1]]]}}},
          "layers": [
            {"id": "background", "type": "background", "paint": {"background-color": "white"}},
            {"id": "area", "type": "fill", "source": "area", "metadata": )JSON" +
                                metadata + R"JSON(, "paint": {"fill-color": "rgb(0, 128, 0)"}}
          ]
        })JSON");
        map.jumpTo(CameraOptions().withCenter(LatLng{0, 0}).withZoom(10));
    }

    // The red of the centre pixel once the map has loaded and drawn `frames` more frames: 0 for the fill, 255 for
    // the background.
    uint8_t redAfter(int frames) {
        PremultipliedImage image;
        for (int i = 0; i < 500 && !map.isFullyLoaded(); ++i) {
            image = frame();
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        for (int i = 0; i < frames; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            image = frame();
        }
        return image.data[(32 * 64 + 32) * 4];
    }

    PremultipliedImage frame() {
        loop.runOnce();
        frontend.renderFrame();
        gfx::BackendScope guard{*frontend.getBackend()};
        return frontend.readStillImage();
    }
};

} // namespace

TEST(TileFades, AFillFadesInOnItsFirstTile) {
    EXPECT_EQ(0, FadingFill("{}").redAfter(2)) << "without the key the fill shows at once";
    EXPECT_GT(FadingFill(R"({"parchment:tile-fade": 100000000})").redAfter(2), 250) << "a long fade has barely begun";
    EXPECT_EQ(0, FadingFill(R"({"parchment:tile-fade": 1})").redAfter(4)) << "a short fade is over";
}
