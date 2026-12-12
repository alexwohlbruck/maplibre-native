#include <mln/test/util.hpp>

#include <mln/test/stub_file_source.hpp>
#include <mln/test/map_adapter.hpp>

#include <mln/gfx/backend_scope.hpp>
#include <mln/gfx/context.hpp>
#include <mln/gfx/headless_frontend.hpp>
#include <mln/gfx/rendering_stats.hpp>
#include <mln/map/camera.hpp>
#include <mln/map/decks.hpp>
#include <mln/map/landmarks.hpp>
#include <mln/map/map_observer.hpp>
#include <mln/map/map_options.hpp>
#include <mln/map/objects.hpp>
#include <mln/map/render_quality.hpp>
#include <mln/map/mode.hpp>
#include <mln/renderer/renderer.hpp>
#include <mln/shading/shading_json.hpp>
#include <mln/style/style.hpp>
#include <mln/style/terrain.hpp>
#include <mln/util/io.hpp>
#include <mln/tiles3d/session.hpp>
#include <mln/util/run_loop.hpp>

#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

#include <array>
#include <chrono>
#include <cstdlib>
#include <limits>
#include <map>
#include <cmath>
#include <regex>
#include <thread>

using namespace mln;
using namespace std::chrono_literals;

namespace {

struct FrameCounter : MapObserver {
    int frames = 0;
    void onWillStartRenderingFrame() override { frames++; }
};

// A render test's scene in a map that renders continuously, its `local://` fixtures read from metrics/integration and
// its 3D layers set as the render test's operations set them, with every entrance animated.
struct ContinuousScene {
    util::RunLoop loop;
    FrameCounter counter;
    std::shared_ptr<StubFileSource> fileSource = std::make_shared<StubFileSource>(ResourceOptions::Default(),
                                                                                  ClientOptions());
    HeadlessFrontend frontend{
        {256, 256}, 1, gfx::HeadlessBackend::SwapBehaviour::NoFlush, gfx::ContextMode::Unique, std::nullopt, true};
    MapAdapter map{
        frontend, counter, fileSource, MapOptions().withMapMode(MapMode::Continuous).withSize(frontend.getSize())};

    static std::shared_ptr<const std::string> fixture(const std::string& url) {
        const std::string prefix = "local://";
        if (url.rfind(prefix, 0) != 0) return nullptr;
        auto path = url.substr(prefix.size());
        if (const auto query = path.find('?'); query != std::string::npos) path.resize(query);
        try {
            return std::make_shared<std::string>(util::read_file("metrics/integration/" + path));
        } catch (...) {
            return nullptr;
        }
    }

    explicit ContinuousScene(const std::string& test)
        : ContinuousScene(util::read_file("metrics/integration/render-tests/" + test + "/style.json"), true) {}

    ContinuousScene(const std::string& styleJSON, bool) {
        fileSource->response = [](const Resource& resource) -> std::optional<Response> {
            Response response;
            if (auto data = fixture(resource.url)) {
                response.data = std::move(data);
            } else {
                response.noContent = true;
            }
            return response;
        };
        rapidjson::Document style;
        style.Parse(styleJSON.c_str());
        rapidjson::Value none(rapidjson::kArrayType);
        const auto& metadata = style["metadata"]["test"];
        for (const auto& op : (metadata.HasMember("operations") ? metadata["operations"] : none).GetArray()) {
            const std::string name = op[0].GetString();
            if (name == "setObjects") {
                ObjectOptions options;
                options.models = fixture(op[1]["models"].GetString());
                options.reducedMotion = false;
                map.setObjects(options);
            } else if (name == "setLandmarks") {
                LandmarkOptions options;
                options.sourceID = op[1]["sourceID"].GetString();
                if (op[1].HasMember("modelURL")) options.modelURL = op[1]["modelURL"].GetString();
                options.reducedMotion = false;
                map.setLandmarks(options);
            } else if (name == "setDecks") {
                DeckOptions options;
                options.detailSourceID = op[1]["detailSourceID"].GetString();
                map.setDecks(options);
            } else if (name == "setShading") {
                rapidjson::StringBuffer buffer;
                rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
                op[1].Accept(writer);
                map.setShading(shading::shadingFromJSON(buffer.GetString()));
            }
        }
        style["metadata"].SetObject();
        rapidjson::StringBuffer buffer;
        rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
        style.Accept(writer);
        map.getStyle().loadJSON(buffer.GetString());
    }

    gfx::RenderingStats stats() {
        gfx::BackendScope scope{*frontend.getBackend()};
        return frontend.getBackend()->getContext().renderingStats();
    }

    // Frames drawn over `duration` of the run loop.
    int framesOver(std::chrono::milliseconds duration) {
        const int before = counter.frames;
        const auto until = std::chrono::steady_clock::now() + duration;
        while (std::chrono::steady_clock::now() < until) {
            loop.runOnce();
            std::this_thread::sleep_for(2ms);
        }
        return counter.frames - before;
    }
};

} // namespace

// Once everything has loaded and every entrance has played (plants growing in, landmarks rising, the flags' wave),
// nothing asks for another frame: the map draws none while it is still.
class IdleFrames : public testing::TestWithParam<const char*> {};

TEST_P(IdleFrames, AStillMapDrawsNoFrames) {
    ContinuousScene scene(GetParam());
    const int settling = scene.framesOver(6000ms);
    EXPECT_GT(settling, 0) << "the scene drew";
    EXPECT_EQ(0, scene.framesOver(2000ms)) << "frames drawn while nothing moved";
}

INSTANTIATE_TEST_SUITE_P(
    Scenes,
    IdleFrames,
    testing::Values("objects/terrain", "landmarks/lawn-objects", "decks/shadow", "objects/lamplight-terrain"));

// Drawing the same scene again, or nudging the camera within the tiles already drawn, makes nothing new on the GPU:
// no vertex array objects and no vertex or index buffers. On OpenGL each costs a driver round trip, and a frame that
// remade every drawable's (a thousand vertex arrays a frame on a phone) runs at a few frames a second.
class SteadyFrames : public testing::TestWithParam<const char*> {};

TEST_P(SteadyFrames, RedrawingMakesNoBuffersOrVertexArrays) {
    ContinuousScene scene(GetParam());
    scene.framesOver(6000ms);
    const auto before = scene.stats();
    const auto center = *scene.map.getCameraOptions().center;
    int frames = 0;
    for (int i = 0; i < 12; i++) {
        // Alternately a repaint of the same view and a pan of about a pixel
        if (i % 2) {
            scene.map.jumpTo(
                CameraOptions().withCenter(LatLng{center.latitude(), center.longitude() + 1e-6 * (i % 4)}));
        } else {
            scene.map.triggerRepaint();
        }
        frames += scene.framesOver(60ms);
    }
    EXPECT_GE(frames, 10) << "the scene drew again";
    const auto after = scene.stats();
    EXPECT_EQ(before.numVertexArraysCreated, after.numVertexArraysCreated) << "vertex arrays made while redrawing";
#if MLN_RENDER_BACKEND_OPENGL
    // Metal takes a new buffer for uniforms that change, from its own pool
    EXPECT_EQ(before.totalBuffers, after.totalBuffers) << "buffers made while redrawing";
#endif
}

// New ground under the same scene (the drawn terrain changes as the camera moves) stands the objects and landmarks
// on it again, keeping their drawables: their instances are written again, nothing is made.
TEST_P(SteadyFrames, NewGroundMakesNoVertexArrays) {
    ContinuousScene scene(GetParam());
    auto* terrain = scene.map.getStyle().getTerrain();
    if (!terrain) GTEST_SKIP() << "no terrain";
    scene.framesOver(6000ms);
    // The first change of height may meet ground drawables not yet made
    terrain->setExaggeration(terrain->getExaggeration() * 1.01f);
    scene.framesOver(500ms);
    const auto vertexArrays = scene.stats().numVertexArraysCreated;
    for (int i = 0; i < 4; i++) {
        terrain->setExaggeration(terrain->getExaggeration() * (i % 2 ? 1.01f : 1 / 1.01f));
        scene.framesOver(300ms);
    }
    EXPECT_EQ(vertexArrays, scene.stats().numVertexArraysCreated) << "vertex arrays made for new ground";
}

// A camera moving every frame, as guidance's following camera does: a jump each frame round a small loop. Once a first
// lap has drawn what the loop shows, further laps rebuild nothing: no landmark, object model or terrain tile is made
// again for a camera that only moves. Terrain tiles crossing the edge of the view are built as they come in, so a few
// vertex arrays are allowed for them; before, two laps made 26 to 724.
TEST_P(SteadyFrames, AMovingCameraRebuildsNothing) {
    ContinuousScene scene(GetParam());
    scene.framesOver(6000ms);
    const auto start = scene.map.getCameraOptions();
    const auto centre = *start.center;
    const auto lap = [&] {
        int frames = 0;
        for (int i = 0; i < 90; i++) {
            const double angle = i * 2 * M_PI / 90;
            scene.map.jumpTo(CameraOptions().withCenter(
                LatLng{centre.latitude() + 2e-5 * std::sin(angle), centre.longitude() + 2e-5 * std::cos(angle)}));
            frames += scene.framesOver(16ms);
        }
        return frames;
    };
    lap();
    scene.framesOver(1000ms);
    lap();
    const auto vertexArrays = scene.stats().numVertexArraysCreated;
    EXPECT_GE(lap() + lap(), 60) << "the scene drew as the camera moved";
    EXPECT_LE(scene.stats().numVertexArraysCreated - vertexArrays, 8u) << "vertex arrays made while the camera moved";
}

INSTANTIATE_TEST_SUITE_P(Scenes,
                         SteadyFrames,
                         testing::Values("objects/terrain",
                                         "landmarks/lawn-objects",
                                         "decks/shadow",
                                         "objects/lamplight-terrain",
                                         "shading/terrain",
                                         "terrain/fill-extrusion-occluded",
                                         "landmarks/terrain-fill"));

// A symbol drawable whose symbols are all hidden draws nothing, so it is left out: of six labels at one point, each its
// own sort key and so its own drawables, only the one placed is drawn, its halo and its fill.
TEST(HiddenSymbols, OnlyDrawablesWithASymbolShowingAreDrawn) {
    std::string features;
    for (int key = 0; key < 6; key++) {
        features += (key ? "," : "") + std::string(R"({"type":"Feature","properties":{"key":)") + std::to_string(key) +
                    R"(},"geometry":{"type":"Point","coordinates":[0,0]}})";
    }
    ContinuousScene scene(R"({"version":8,"metadata":{"test":{}},"center":[0,0],"zoom":2,
        "glyphs":"local://../../test/fixtures/resources/glyphs.pbf?{fontstack}{range}",
        "sources":{"points":{"type":"geojson","data":{"type":"FeatureCollection","features":[)" +
                              features + R"(]}}},
        "layers":[{"id":"labels","type":"symbol","source":"points","layout":{"symbol-sort-key":["get","key"],
            "text-field":["to-string",["get","key"]],"text-font":["Open Sans Semibold","Arial Unicode MS Bold"]},
            "paint":{"text-halo-width":2,"text-halo-color":"white"}}]})",
                          true);
    scene.framesOver(3000ms);
    scene.map.triggerRepaint();
    scene.framesOver(100ms);
    EXPECT_EQ(2, scene.stats().numDrawCalls);
}

#if MLN_RENDER_BACKEND_METAL
// Metal times each render pass with stage-boundary timestamps (`MTLCounterSampleBuffer`), as OpenGL ES does with timer
// queries: a redrawn scene reports its translucent pass, and a frame that is the sum of its passes.
TEST(GpuTimings, MetalReportsEachPass) {
    ContinuousScene scene("objects/terrain");
    scene.framesOver(3000ms);
    for (int i = 0; i < 4; i++) {
        scene.map.triggerRepaint();
        scene.framesOver(60ms);
    }
    const auto stats = scene.stats();
    const auto pass = [&](gfx::GpuPass p) {
        return stats.gpuPassMs[static_cast<std::size_t>(p)];
    };
    EXPECT_GT(pass(gfx::GpuPass::Translucent), 0);
    double sum = 0;
    for (const auto ms : stats.gpuPassMs) sum += std::max(ms, 0.0);
    EXPECT_NEAR(sum, stats.gpuFrameMs, 1e-9);
}
#endif

// The objects' shadow casts are enabled by height as each shadow map is drawn, after the upload: one left out of an
// upload while another drawable of its model grew their shared instance buffer drew from the freed buffer (Metal
// crashed binding it). A camera zooming in and out over the woods grows and shrinks each model's instances. An attribute
// a building cast reads from a uniform (its ground, flat) still needs a buffer at its index under Metal's validation.
class ShadowCasts : public testing::TestWithParam<const char*> {};

TEST_P(ShadowCasts, ZoomingOverObjectsDrawsEachCastFromALiveBuffer) {
    ContinuousScene scene(GetParam());
    scene.framesOver(4000ms);
    const auto start = scene.map.getCameraOptions();
    int frames = 0;
    for (int i = 0; i < 120; i++) {
        const double angle = i * 2 * M_PI / 40;
        scene.map.jumpTo(CameraOptions()
                             .withZoom(*start.zoom - 1.5 + 1.5 * std::sin(angle))
                             .withBearing(start.bearing.value_or(0) + i * 3));
        frames += scene.framesOver(16ms);
    }
    EXPECT_GE(frames, 60) << "the scene drew as the camera moved";
    EXPECT_EQ(scene.stats().numUnboundVertexReads, 0u) << "every attribute a draw reads has a buffer bound";
}

INSTANTIATE_TEST_SUITE_P(Scenes,
                         ShadowCasts,
                         testing::Values("objects/shadows-woods", "objects/shadows-street", "objects/lamplight-terrain"));

// A map whose padding or size changes mid-session draws as one that started that way: nothing the terrain, its drapes
// or the shading keep between frames is sized or placed for the old viewport (on Android, opening a sheet that padded
// the map left the ground below the middle of the screen lighter).
class ViewportChanges : public testing::TestWithParam<const char*> {};

namespace {

PremultipliedImage settled(ContinuousScene& scene) {
    scene.framesOver(2500ms);
    scene.map.triggerRepaint();
    scene.framesOver(200ms);
    gfx::BackendScope backendScope{*scene.frontend.getBackend()};
    return scene.frontend.readStillImage();
}

std::size_t differingPixels(const PremultipliedImage& a, const PremultipliedImage& b) {
    if (a.size != b.size) return std::numeric_limits<std::size_t>::max();
    std::size_t count = 0;
    for (std::size_t i = 0; i < a.bytes(); i += 4) {
        int most = 0;
        for (std::size_t c = 0; c < 4; c++) most = std::max(most, std::abs(int(a.data[i + c]) - int(b.data[i + c])));
        count += most > 24;
    }
    return count;
}

} // namespace

TEST_P(ViewportChanges, NewPaddingDrawsAsAMapThatStartedWithIt) {
    const EdgeInsets padding{0, 0, 128, 0};
    ContinuousScene changed(GetParam());
    changed.framesOver(6000ms);
    changed.map.jumpTo(CameraOptions().withPadding(padding));
    const auto after = settled(changed);

    ContinuousScene fresh(GetParam());
    fresh.map.jumpTo(CameraOptions().withPadding(padding));
    fresh.framesOver(6000ms);
    const auto expected = settled(fresh);
    EXPECT_LT(differingPixels(after, expected), after.size.area() / 200) << "pixels drawn differently";
}

TEST_P(ViewportChanges, NewSizeDrawsAsAMapThatStartedWithIt) {
    const Size size{256, 384};
    ContinuousScene changed(GetParam());
    changed.framesOver(6000ms);
    changed.frontend.setSize(size);
    changed.map.setSize(size);
    const auto after = settled(changed);

    ContinuousScene fresh(GetParam());
    fresh.frontend.setSize(size);
    fresh.map.setSize(size);
    fresh.framesOver(6000ms);
    const auto expected = settled(fresh);
    EXPECT_LT(differingPixels(after, expected), after.size.area() / 200) << "pixels drawn differently";
}

INSTANTIATE_TEST_SUITE_P(Scenes,
                         ViewportChanges,
                         testing::Values("shading/terrain", "shading/ground-occlusion", "objects/lamplight-terrain"));

TEST(ClippingMasks, ReusesIntactMasksAcrossSources) {
    util::RunLoop loop;
    HeadlessFrontend frontend({256, 256}, 1.0f);
    MapObserver observer;
    auto fileSource = std::make_shared<StubFileSource>(ResourceOptions::Default(), ClientOptions());
    const auto tileBytes = std::make_shared<const std::string>(util::read_file("test/fixtures/resources/vector.tile"));
    fileSource->response = [&](const Resource&) -> std::optional<Response> {
        Response response;
        response.data = tileBytes;
        return response;
    };

    MapAdapter map(frontend,
                   observer,
                   fileSource,
                   MapOptions().withMapMode(MapMode::Static).withSize(frontend.getSize()));
    map.getStyle().loadJSON(R"JSON({
        "version": 8,
        "sources": {
            "a": {"type": "vector", "tiles": ["https://example.test/a/{z}/{x}/{y}.pbf"], "minzoom": 0, "maxzoom": 14},
            "b": {"type": "vector", "tiles": ["https://example.test/b/{z}/{x}/{y}.pbf"], "minzoom": 0, "maxzoom": 14}
        },
        "layers": [
            {"id": "fa", "type": "fill", "source": "a", "source-layer": "water", "paint": {"fill-color": "#ff0000"}},
            {"id": "fb", "type": "fill", "source": "b", "source-layer": "water", "paint": {"fill-color": "#00ff00"}}
        ]
    })JSON");
    map.jumpTo(CameraOptions().withCenter(LatLng{0.0, 0.0}).withZoom(4.0));
    const auto result = frontend.render(map);
    // Both sources cover the exact same tile set, so source "b" reuses source "a"'s stencil masks.
    EXPECT_EQ(result.stats.stencilUpdates, 1);
}

namespace {

std::string meshStyle() {
    return R"({"version":8,"metadata":{"test":{}},"center":[-80.8431,35.2271],"zoom":16,"pitch":0,
        "sources":{"mesh":{"type":"3d-tiles","url":"local://tiles/3dtiles/charlotte/tileset.json"}},
        "layers":[{"id":"background","type":"background","paint":{"background-color":"#ff00ff"}},
                  {"id":"mesh","type":"mesh-3d","source":"mesh"}]})";
}

std::size_t pixelsUnlike(const PremultipliedImage& image, std::array<uint8_t, 3> colour) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < image.bytes(); i += 4) {
        count += image.data[i] != colour[0] || image.data[i + 1] != colour[1] || image.data[i + 2] != colour[2];
    }
    return count;
}

} // namespace

// Android's emulator removes every layer's drawables before each frame (RenderOrchestrator's Goldfish mitigation). The
// photorealistic mesh builds them again from the tiles it keeps on the GPU, so it draws as on a device and asks for
// each tile once; before, it dropped its tiles with their drawables and fetched them again every frame.
TEST(Mesh3DLayer, DrawsWhenEveryFrameRemovesTheDrawables) {
    const auto drawn = [](bool mitigation, std::map<std::string, int>& requests) {
        ContinuousScene scene(meshStyle(), true);
        auto respond = scene.fileSource->response;
        scene.fileSource->response = [&, respond](const Resource& resource) {
            requests[resource.url]++;
            return respond(resource);
        };
        scene.frontend.getRenderer()->enableAndroidEmulatorGoldfishMitigation(mitigation);
        // Every tile loaded and uploaded, a few a frame, however busy the machine
        scene.framesOver(4000ms);
        return settled(scene);
    };
    std::map<std::string, int> deviceRequests;
    std::map<std::string, int> emulatorRequests;
    const auto device = drawn(false, deviceRequests);
    const auto emulator = drawn(true, emulatorRequests);
    EXPECT_GT(pixelsUnlike(device, {255, 0, 255}), device.size.area() / 4) << "the mesh drew";
    EXPECT_LT(differingPixels(emulator, device), device.size.area() / 200) << "pixels drawn differently";
    EXPECT_EQ(deviceRequests, emulatorRequests);
}

namespace {

/// The charlotte fixture as Google serves it: each root answer's links name a new session (S1, S2, …) and the root that
/// named them (`tree=1`, `tree=2`, …), and a tile `answer` refuses, given its session and URL, is answered with that
/// status, as Google answers an expired session with a 400.
struct GoogleSessions {
    int roots = 0;
    std::map<std::string, int> sessionsAsked;
    std::function<std::optional<int>(const std::string& session, const std::string& url)> answer;

    void serve(ContinuousScene& scene) {
        scene.fileSource->response = [this](const Resource& resource) -> std::optional<Response> {
            Response response;
            const std::string path = resource.url.substr(0, resource.url.find('?'));
            auto data = ContinuousScene::fixture(resource.url);
            if (path.ends_with("charlotte/tileset.json")) {
                ++roots;
                const std::string query = "?session=S" + std::to_string(roots) + "&tree=" + std::to_string(roots);
                static const std::regex uri(R"re("uri"\s*:\s*"([^"?]+)")re");
                response.data = std::make_shared<std::string>(
                    std::regex_replace(*data, uri, "\"uri\": \"$1" + query + "\""));
                return response;
            }
            const auto session = tiles3d::sessionParamOf(resource.url);
            if (path.find("3dtiles") != std::string::npos) {
                sessionsAsked[session.value_or("")]++;
                if (const auto status = answer(session.value_or(""), resource.url)) {
                    response.error = std::make_unique<Response::Error>(Response::Error::Reason::Other,
                                                                       "HTTP status code " + std::to_string(*status));
                    return response;
                }
            }
            if (data) {
                response.data = std::move(data);
            } else {
                response.noContent = true;
            }
            return response;
        };
    }
};

} // namespace

// Google's Photorealistic 3D session expires after 3 to 4 hours, and a tile asked for with it gets a 400. The web app
// then asks the root again, without the session, takes the fresh session from its links for every later request,
// and asks for the failed tiles once more (web/src/lib/imagery/photorealistic-session.ts). Here the first session is
// expired from the start: the root is asked twice, and the mesh draws from tiles asked for with the second session,
// on the paths the first root's tilesets named.
TEST(Mesh3DLayer, AnExpiredSessionIsRenewedFromTheRoot) {
    ContinuousScene scene(meshStyle(), true);
    GoogleSessions google;
    google.answer = [](const std::string& session, const std::string&) {
        return session == "S1" ? std::optional<int>(400) : std::nullopt;
    };
    google.serve(scene);
    scene.framesOver(4000ms);
    const auto image = settled(scene);
    EXPECT_EQ(2, google.roots);
    EXPECT_GT(google.sessionsAsked["S1"], 0);
    EXPECT_GT(google.sessionsAsked["S2"], 0);
    EXPECT_GT(pixelsUnlike(image, {255, 0, 255}), image.size.area() / 4) << "the mesh drew";
}

// Should the paths an old root named refuse the fresh session, the tile tree is read again from the root the renewal
// fetched, so every path is one the fresh session names: no further root request, and the mesh draws.
TEST(Mesh3DLayer, PathsThatRefuseTheFreshSessionAreReadAgainFromTheRenewedRoot) {
    ContinuousScene scene(meshStyle(), true);
    GoogleSessions google;
    google.answer = [](const std::string& session, const std::string& url) {
        const bool oldPath = url.find("tree=1") != std::string::npos;
        return session == "S1" || (oldPath && session != "S1") ? std::optional<int>(400) : std::nullopt;
    };
    google.serve(scene);
    scene.framesOver(4000ms);
    const auto image = settled(scene);
    EXPECT_EQ(2, google.roots);
    EXPECT_GT(google.sessionsAsked["S2"], 0);
    EXPECT_GT(pixelsUnlike(image, {255, 0, 255}), image.size.area() / 4) << "the mesh drew";
}

// A tile still refused with the fresh session is not asked for again, and the root is asked at most once every 10
// minutes, each root request being billed.
TEST(Mesh3DLayer, ASessionIsRenewedAtMostOnceAnInterval) {
    ContinuousScene scene(meshStyle(), true);
    GoogleSessions google;
    google.answer = [](const std::string&, const std::string&) { return std::optional<int>(400); };
    google.serve(scene);
    scene.framesOver(3000ms);
    const auto asked = google.sessionsAsked;
    scene.framesOver(1000ms);
    EXPECT_EQ(2, google.roots);
    EXPECT_EQ(asked, google.sessionsAsked) << "tiles asked for again";
}

// A refusal (signed out, no permission, the day's budget spent, no Google key) still stops the source: no renewal.
TEST(Mesh3DLayer, ARefusalStopsWithoutRenewing) {
    for (const int status : {401, 403, 429, 501}) {
        ContinuousScene scene(meshStyle(), true);
        GoogleSessions google;
        google.answer = [status](const std::string&, const std::string&) { return std::optional<int>(status); };
        google.serve(scene);
        scene.framesOver(2000ms);
        EXPECT_EQ(1, google.roots) << status;
        const auto asked = google.sessionsAsked;
        scene.framesOver(1000ms);
        EXPECT_EQ(asked, google.sessionsAsked) << status;
    }
}

// A pan away and back over terrain: the tiles that come back into view take their drape targets back, bake and all,
// and the terrain and raster tiles their drawables. The return makes and bakes no drape; what it builds is the
// background's tile quads and an object model at most (6 drawables before).
class ReturningTiles : public testing::TestWithParam<const char*> {};

TEST_P(ReturningTiles, APanBackMakesAndBakesNoDrapes) {
    ContinuousScene scene(GetParam());
    const auto before = settled(scene);
    scene.map.moveBy({-256, 0});
    scene.framesOver(1500ms);
    const auto away = scene.stats();
    scene.map.moveBy({256, 0});
    const auto after = settled(scene);
    const auto back = scene.stats();
    EXPECT_EQ(away.numDrapeTargetsCreated, back.numDrapeTargetsCreated) << "drape targets made";
    EXPECT_EQ(away.numDrapeTargetsRendered, back.numDrapeTargetsRendered) << "drapes baked";
    EXPECT_GT(back.numDrapeTargetsReused, away.numDrapeTargetsReused) << "drape targets taken back";
    EXPECT_LE(back.numDrawablesAdded - away.numDrawablesAdded, 2) << "drawables built";
    EXPECT_LT(differingPixels(after, before), before.size.area() / 200) << "pixels drawn differently";
}

// A pinch in over terrain draws, once settled, as a map that opened at the zoom it ended at: every drape the zoom
// passed through is replaced by one baked for the tiles of the final zoom, in the load modes and qualities the apps
// switch between.
TEST_P(ReturningTiles, AZoomInDrapesAsAMapThatStartedThere) {
    for (const auto& [mode, quality] : {std::pair{TerrainLoadMode::Balanced, RenderQuality::High},
                                        std::pair{TerrainLoadMode::Performance, RenderQuality::Battery}}) {
        const auto setUp = [&](ContinuousScene& scene) {
            scene.map.setTerrainLoadMode(mode);
            scene.map.setRenderQuality(quality);
        };
        ContinuousScene zoomed(GetParam());
        setUp(zoomed);
        settled(zoomed);
        const double from = *zoomed.map.getCameraOptions().zoom;
        const double to = from + 1.5;
        zoomed.map.setGestureInProgress(true);
        for (int step = 1; step <= 30; ++step) {
            zoomed.map.jumpTo(CameraOptions().withZoom(from + (to - from) * step / 30));
            zoomed.framesOver(16ms);
        }
        zoomed.map.setGestureInProgress(false);
        const auto after = settled(zoomed);

        ContinuousScene fresh(GetParam());
        setUp(fresh);
        fresh.map.jumpTo(CameraOptions().withZoom(to));
        const auto expected = settled(fresh);
        EXPECT_LT(differingPixels(after, expected), after.size.area() / 200)
            << "pixels drawn differently in load mode " << static_cast<int>(mode);
    }
}

INSTANTIATE_TEST_SUITE_P(Scenes, ReturningTiles, testing::Values("objects/terrain", "terrain/fill-extrusion-occluded"));

namespace {

// A draped scene over terrain in one of two looks, as the apps switch between their light and dark styles: the same
// sources and layer ids, other colours.
std::string appearanceStyle(bool dark) {
    std::string style = R"({"version":8,"metadata":{"test":{}},"center":[11.52517,47.34487],"zoom":11.5,"pitch":45,
        "sources":{
            "terrain":{"type":"raster-dem","tiles":["local://tiles/terrain-shading/{z}-{x}-{y}.terrain.png"],
                       "maxzoom":12,"tileSize":256},
            "shapes":{"type":"geojson","data":{"type":"FeatureCollection","features":[
                {"type":"Feature","properties":{"kind":"park"},"geometry":{"type":"Polygon",
                    "coordinates":[[[11.3,47.2],[11.5,47.2],[11.5,47.5],[11.3,47.5],[11.3,47.2]]]}},
                {"type":"Feature","properties":{"kind":"water"},"geometry":{"type":"Polygon",
                    "coordinates":[[[11.55,47.25],[11.8,47.25],[11.8,47.45],[11.55,47.45],[11.55,47.25]]]}},
                {"type":"Feature","properties":{},"geometry":{"type":"LineString",
                    "coordinates":[[11.2,47.2],[11.9,47.5]]}}]}}},
        "terrain":{"source":"terrain","exaggeration":1},
        "layers":[
            {"id":"background","type":"background","paint":{"background-color":"BACKGROUND"}},
            {"id":"areas","type":"fill","source":"shapes","filter":["has","kind"],
             "paint":{"fill-color":["match",["get","kind"],"park","PARK","WATER"]}},
            {"id":"roads","type":"line","source":"shapes","filter":["!",["has","kind"]],
             "paint":{"line-color":"ROAD","line-width":6}}]})";
    const auto replace = [&](const std::string& from, const std::string& to) {
        style.replace(style.find(from), from.size(), to);
    };
    replace("BACKGROUND", dark ? "#1c2230" : "#f4f1ea");
    replace("PARK", dark ? "#25402c" : "#cfe8c4");
    replace("WATER", dark ? "#0e1a33" : "#a8c8f0");
    replace("ROAD", dark ? "#5560a0" : "#ffffff");
    return style;
}

PremultipliedImage openedInDark() {
    ContinuousScene scene(appearanceStyle(true), true);
    return settled(scene);
}

} // namespace

// The apps load their dark style over the light one when the appearance changes. Every drape then shows the dark
// style, whether its tile was in view at the change or came back into view after it, with its kept target and bake.
TEST(AppearanceChange, DrapesInViewTakeTheNewStyle) {
    ContinuousScene scene(appearanceStyle(false), true);
    settled(scene);
    scene.map.getStyle().loadJSON(appearanceStyle(true));
    const auto after = settled(scene);
    const auto expected = openedInDark();
    EXPECT_LT(differingPixels(after, expected), after.size.area() / 200) << "pixels drawn in the light style";
}

TEST(AppearanceChange, TilesComingBackAfterTheChangeTakeTheNewStyle) {
    ContinuousScene scene(appearanceStyle(false), true);
    settled(scene);
    scene.map.moveBy({-256, 0});
    scene.framesOver(1500ms);
    scene.map.getStyle().loadJSON(appearanceStyle(true));
    scene.framesOver(1500ms);
    scene.map.moveBy({256, 0});
    const auto after = settled(scene);
    const auto expected = openedInDark();
    EXPECT_LT(differingPixels(after, expected), after.size.area() / 200) << "pixels drawn in the light style";
}

TEST(AppearanceChange, TilesLeavingAndComingBackAfterTheChangeTakeTheNewStyle) {
    ContinuousScene scene(appearanceStyle(false), true);
    settled(scene);
    scene.map.getStyle().loadJSON(appearanceStyle(true));
    scene.framesOver(100ms);
    scene.map.moveBy({-256, 0});
    scene.framesOver(1500ms);
    scene.map.moveBy({256, 0});
    const auto after = settled(scene);
    const auto expected = openedInDark();
    EXPECT_LT(differingPixels(after, expected), after.size.area() / 200) << "pixels drawn in the light style";
}

TEST(AppearanceChange, AChangeDuringAPanTakesTheNewStyle) {
    ContinuousScene scene(appearanceStyle(false), true);
    settled(scene);
    scene.map.setGestureInProgress(true);
    for (int step = 0; step < 40; ++step) {
        if (step == 10) scene.map.getStyle().loadJSON(appearanceStyle(true));
        scene.map.moveBy({step < 20 ? -16.0 : 16.0, 0});
        scene.framesOver(16ms);
    }
    scene.map.setGestureInProgress(false);
    const auto after = settled(scene);
    const auto expected = openedInDark();
    EXPECT_LT(differingPixels(after, expected), after.size.area() / 200) << "pixels drawn in the light style";
}

TEST(AppearanceChange, ALayerChangedAloneTakesItsNewColours) {
    ContinuousScene scene(appearanceStyle(false), true);
    settled(scene);
    auto& style = scene.map.getStyle();
    EXPECT_FALSE(style.setLayerPropertiesFromJSON(
        "areas", R"({"paint":{"fill-color":["match",["get","kind"],"park","#25402c","#0e1a33"]}})"));
    EXPECT_FALSE(style.setLayerPropertiesFromJSON("roads", R"({"paint":{"line-color":"#5560a0"}})"));
    const auto after = settled(scene);
    auto expectedStyle = appearanceStyle(false);
    for (const auto& [from, to] : {std::pair{"#cfe8c4", "#25402c"}, std::pair{"#a8c8f0", "#0e1a33"},
                                  std::pair{"#ffffff", "#5560a0"}}) {
        expectedStyle.replace(expectedStyle.find(from), 7, to);
    }
    ContinuousScene fresh(expectedStyle, true);
    const auto expected = settled(fresh);
    EXPECT_LT(differingPixels(after, expected), after.size.area() / 200) << "pixels drawn in the old colours";
}

TEST(AppearanceChange, PaintChangesWhileTilesAreAwayReachThemWhenTheyComeBack) {
    ContinuousScene scene(appearanceStyle(false), true);
    settled(scene);
    scene.map.moveBy({-256, 0});
    scene.framesOver(1500ms);
    auto& style = scene.map.getStyle();
    EXPECT_FALSE(style.setLayerPropertiesFromJSON("background", R"({"paint":{"background-color":"#1c2230"}})"));
    EXPECT_FALSE(style.setLayerPropertiesFromJSON(
        "areas", R"({"paint":{"fill-color":["match",["get","kind"],"park","#25402c","#0e1a33"]}})"));
    EXPECT_FALSE(style.setLayerPropertiesFromJSON("roads", R"({"paint":{"line-color":"#5560a0"}})"));
    scene.framesOver(1500ms);
    scene.map.moveBy({256, 0});
    const auto after = settled(scene);
    const auto expected = openedInDark();
    EXPECT_LT(differingPixels(after, expected), after.size.area() / 200) << "pixels drawn in the light style";
}

// Without terrain the mesh's streets go to sea level, but only once a drawn tile has measured the ground. Until then a
// pitched camera lower than the fixture's ellipsoid height (198 m) must still find its tiles in view, or none is ever
// drawn to measure it.
TEST(Mesh3DLayer, DrawsUnderAPitchedCameraBelowItsHeight) {
    auto style = meshStyle();
    const std::string flat = R"("zoom":16,"pitch":0)";
    style.replace(style.find(flat), flat.size(), R"("zoom":16.5,"pitch":60)");
    ContinuousScene scene(style, true);
    scene.framesOver(3000ms);
    const auto image = settled(scene);
    EXPECT_GT(pixelsUnlike(image, {255, 0, 255}), image.size.area() / 2) << "the mesh drew";
}
