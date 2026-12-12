#include <mln/test/util.hpp>
#include <mln/test/stub_file_source.hpp>
#include <mln/test/map_adapter.hpp>

#include <mln/gfx/backend_scope.hpp>
#include <mln/gfx/headless_frontend.hpp>
#include <mln/map/camera.hpp>
#include <mln/map/map_options.hpp>
#include <mln/map/mode.hpp>
#include <mln/style/layers/line_layer.hpp>
#include <mln/style/sources/geojson_source.hpp>
#include <mln/style/style.hpp>
#include <mln/util/image.hpp>
#include <mln/util/run_loop.hpp>

#include <mapbox/geojson.hpp>

#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>

using namespace mln;

namespace {

// A route across the middle of the view, and the same route a little north of it.
constexpr const char* routeGeoJSON = R"({"type": "LineString", "coordinates": [[9.5, 46.0], [10.5, 46.0]]})";
constexpr const char* northRouteGeoJSON = R"({"type": "LineString", "coordinates": [[9.5, 46.004], [10.5, 46.004]]})";

// Flat terrain at sea level under green ground tiles that arrive one by one, as a basemap's do.
constexpr const char* terrainStyle = R"({"version": 8, "sources": {
  "dem": {"type": "raster-dem", "tiles": ["http://example.com/dem/{z}-{x}-{y}.png"], "encoding": "mapbox",
          "maxzoom": 11, "tileSize": 256},
  "ground": {"type": "raster", "tiles": ["http://example.com/ground/{z}-{x}-{y}.png"], "tileSize": 256}},
  "terrain": {"source": "dem", "exaggeration": 1.0},
  "layers": [{"id": "bg", "type": "background", "paint": {"background-color": "white"}},
             {"id": "ground", "type": "raster", "source": "ground", "paint": {"raster-fade-duration": 0}}]})";

std::string solidTile(uint8_t r, uint8_t g, uint8_t b) {
    PremultipliedImage image({256, 256});
    for (uint32_t i = 0; i < 256 * 256; ++i) {
        image.data[i * 4 + 0] = r;
        image.data[i * 4 + 1] = g;
        image.data[i * 4 + 2] = b;
        image.data[i * 4 + 3] = 255;
    }
    return encodePNG(image);
}

// Counts the drapes baked on frames that skipped the draped layers' tweakers.
struct BakeObserver : MapObserver {
    int bakedWithoutTweakers = 0;
    void onDidFinishRenderingFrame(const RenderFrameStatus& status) override {
        if (status.renderingStats) bakedWithoutTweakers += status.renderingStats->numDrapeTargetsRenderedWithoutTweakers;
    }
};

// A desktop-sized map at zoom 14 that renders a frame only when the map asks for one, as the apps' views do.
struct IdleDrapeTest {
    BakeObserver observer;
    util::RunLoop loop;
    std::shared_ptr<StubFileSource> fileSource = std::make_shared<StubFileSource>(ResourceOptions::Default(),
                                                                                  ClientOptions());
    // Sea level in Terrain-RGB: (0 + 10000) / 0.1 = 100000 = 1 * 65536 + 134 * 256 + 160
    std::string dem = solidTile(1, 134, 160);
    std::string ground = solidTile(0, 255, 0);
    // Coarser zooms leave the ground white, as a basemap's leave out its streets
    std::string coarseGround = solidTile(240, 240, 240);
    std::map<std::string, std::chrono::steady_clock::time_point> firstAsked;
    // While set, the ground tiles are held back; cleared, they all come at once
    bool holdGround = false;
    HeadlessFrontend frontend{{2560, 1600}, 1};
    MapAdapter map{frontend,
                   observer,
                   fileSource,
                   MapOptions().withMapMode(MapMode::Continuous).withSize(frontend.getSize())};

    explicit IdleDrapeTest(TerrainLoadMode loadMode) {
        fileSource->tileResponse = [this](const Resource& resource) -> std::optional<Response> {
            Response res;
            if (resource.url.find("/ground/") == std::string::npos) {
                res.data = std::make_shared<std::string>(dem);
                return res;
            }
            if (holdGround) return std::nullopt;
            // Up to a second and a half late, a different delay for each tile
            const auto asked = firstAsked.try_emplace(resource.url, std::chrono::steady_clock::now()).first->second;
            const auto delay = std::chrono::milliseconds(std::hash<std::string>{}(resource.url) % 1500);
            if (std::chrono::steady_clock::now() - asked < delay) return std::nullopt;
            const bool fine = resource.tileData && resource.tileData->z >= 14;
            res.data = std::make_shared<std::string>(fine ? ground : coarseGround);
            return res;
        };
        map.setTerrainLoadMode(loadMode);
        map.jumpTo(CameraOptions().withCenter(LatLng{46.0, 10.0}).withZoom(14.0));
        map.getStyle().loadJSON(terrainStyle);
    }

    // Runs the loop for three seconds, `eachTurn` between its turns; the map draws the frames it asks for.
    PremultipliedImage settle(const std::function<void()>& eachTurn = {}) {
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (std::chrono::steady_clock::now() < until) {
            loop.runOnce();
            if (eachTurn) eachTurn();
        }
        gfx::BackendScope guard{*frontend.getBackend()};
        return frontend.readStillImage();
    }

    static double share(const PremultipliedImage& image, bool (*match)(const uint8_t*)) {
        size_t count = 0;
        for (size_t i = 0; i < image.bytes(); i += 4) {
            count += match(image.data.get() + i) ? 1 : 0;
        }
        return double(count) / double(image.bytes() / 4);
    }
    static bool white(const uint8_t* px) { return px[0] > 200 && px[1] > 200 && px[2] > 200; }
    static bool red(const uint8_t* px) { return px[0] > 150 && px[1] < 90 && px[2] < 90; }

    // As the apps' directions screen draws a route: the source's data set, then its casing and line layers
    // taken out and added again under the same ids.
    void drawRoute(bool north) {
        const auto geojson = mapbox::geojson::parse(north ? northRouteGeoJSON : routeGeoJSON);
        if (auto* source = map.getStyle().getSource("route")) {
            static_cast<style::GeoJSONSource*>(source)->setGeoJSON(geojson);
        } else {
            auto added = std::make_unique<style::GeoJSONSource>("route");
            added->setGeoJSON(geojson);
            map.getStyle().addSource(std::move(added));
        }
        map.getStyle().removeLayer("route-line");
        map.getStyle().removeLayer("route-case");
        auto casing = std::make_unique<style::LineLayer>("route-case", "route");
        casing->setLineColor(Color{0.5f, 0.0f, 0.0f, 1.0f});
        casing->setLineWidth(16.0f);
        map.getStyle().addLayer(std::move(casing));
        auto line = std::make_unique<style::LineLayer>("route-line", "route");
        line->setLineColor(Color::red());
        line->setLineWidth(12.0f);
        map.getStyle().addLayer(std::move(line));
    }
};

const char* name(TerrainLoadMode mode) {
    return mode == TerrainLoadMode::Quality ? "Quality" : "Balanced";
}

} // namespace

// A draped layer the app animates (its colour set again every turn) bakes the drapes under it every frame. Under a
// per-frame budget, the drapes still waiting for their ground get their turn too.
TEST(TerrainIdleDrapes, AnAnimatedLayerDoesNotStarveTheOtherDrapes) {
    for (const auto mode : {TerrainLoadMode::Quality, TerrainLoadMode::Balanced}) {
        IdleDrapeTest test(mode);
        auto source = std::make_unique<style::GeoJSONSource>("pulse");
        source->setGeoJSON(
            mapbox::geojson::parse(R"({"type": "LineString", "coordinates": [[9.95, 46.0], [9.96, 46.0]]})"));
        test.map.getStyle().addSource(std::move(source));
        auto layer = std::make_unique<style::LineLayer>("pulse", "pulse");
        layer->setLineWidth(6.0f);
        test.map.getStyle().addLayer(std::move(layer));
        int turn = 0;
        const auto image = test.settle([&] {
            auto* pulse = static_cast<style::LineLayer*>(test.map.getStyle().getLayer("pulse"));
            pulse->setLineColor(Color{0.0f, 0.0f, (++turn % 2) ? 1.0f : 0.5f, 1.0f});
        });
        EXPECT_LT(IdleDrapeTest::share(image, IdleDrapeTest::white), 0.001) << name(mode) << ": unpainted ground";
    }
}

// The directions screen draws its route again while the camera stays still, the same line or a new one: the
// drapes show the line it drew last.
TEST(TerrainIdleDrapes, ARouteDrawnAgainWhileStillIsDraped) {
    for (const auto mode : {TerrainLoadMode::Quality, TerrainLoadMode::Balanced}) {
        IdleDrapeTest test(mode);
        test.drawRoute(false);
        const double drawn = IdleDrapeTest::share(test.settle(), IdleDrapeTest::red);
        ASSERT_GT(drawn, 0.001) << name(mode) << ": the route drapes";

        for (const bool north : {true, false}) {
            test.drawRoute(north);
            const auto image = test.settle();
            EXPECT_GT(IdleDrapeTest::share(image, IdleDrapeTest::red), drawn * 0.95) << name(mode);
            // The centre row is the southern line's
            const uint8_t* middle =
                image.data.get() + ((image.size.height / 2) * image.size.width + image.size.width / 2) * 4;
            EXPECT_EQ(!north, IdleDrapeTest::red(middle)) << name(mode) << ": only the line drawn last shows";
        }
    }
}

// Every ground tile arrives in the same frame, and the drape budget bakes the drapes over the frames after it, in which
// nothing draped changes. Those bakes run the draped layers' tweakers too: without them they came out blank on GL ES
// (the Android apps' Balanced load mode), which the desktop backends draw whole anyway.
TEST(TerrainIdleDrapes, DrapesBakedOnTheFramesAfterAChangeRunTheirTweakers) {
    for (const auto mode : {TerrainLoadMode::Quality, TerrainLoadMode::Balanced}) {
        IdleDrapeTest test(mode);
        test.holdGround = true;
        test.settle();
        // Asked for long enough ago that none of them waits for its delay
        const auto longAgo = std::chrono::steady_clock::now() - std::chrono::seconds(10);
        test.firstAsked.clear();
        test.fileSource->tileResponse = [&, inner = test.fileSource->tileResponse](const Resource& resource) {
            test.firstAsked.try_emplace(resource.url, longAgo);
            return inner(resource);
        };
        test.holdGround = false;
        const auto image = test.settle();
        EXPECT_LT(IdleDrapeTest::share(image, IdleDrapeTest::white), 0.001) << name(mode) << ": unpainted ground";
        EXPECT_EQ(0, test.observer.bakedWithoutTweakers) << name(mode);
    }
}
