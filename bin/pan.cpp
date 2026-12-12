// Pans a continuously rendered map across a scene and prints each frame's render time: the frame time a phone sees
// while the user drags the map, which a still render (mbgl-render, the render tests) does not show.
//
//   mbgl-pan --test /tmp/frame-path/tests/frame-path/style.json --cache /tmp/frame-path/cache.db \
//            --models /tmp/frame-path/objects.pack --zoom 17 --frames 300
//
// The style is a render test's (scripts/parchment/frame-path.mjs writes one), its 3D layers set as its operations
// set them; tiles come from the cache only. It also counts the heap allocations the map thread makes per frame.

#include <mln/gfx/backend_scope.hpp>
#include <mln/gfx/context.hpp>
#include <mln/gfx/headless_frontend.hpp>
#include <mln/gfx/rendering_stats.hpp>
#include <mln/map/camera.hpp>
#include <mln/map/decks.hpp>
#include <mln/map/landmarks.hpp>
#include <mln/map/map.hpp>
#include <mln/map/map_observer.hpp>
#include <mln/map/map_options.hpp>
#include <mln/map/objects.hpp>
#include <mln/shading/shading_json.hpp>
#include <mln/storage/network_status.hpp>
#include <mln/storage/resource_options.hpp>
#include <mln/style/style.hpp>
#include <mln/util/image.hpp>
#include <mln/util/run_loop.hpp>
#include <mln/test/allocation_counter.hpp>

#include <args.hxx>
#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <numeric>
#include <sstream>

using namespace mln;

namespace {

struct Frames : MapObserver {
    int drawn = 0;
    bool loaded = false;
    void onDidFinishRenderingFrame(const RenderFrameStatus&) override { drawn++; }
    void onDidFinishLoadingMap() override { loaded = true; }

    /// Each tile's parse, from its start to its end (time queued behind other work included), in ms: the terrain
    /// source's tiles and every other source's
    std::string terrainSource;
    std::vector<double> terrainParses, otherParses;
    std::map<std::pair<std::string, OverscaledTileID>, std::chrono::steady_clock::time_point> parsing;
    void onTileAction(TileOperation op, const OverscaledTileID& id, const std::string& source) override {
        const auto key = std::pair{source, id};
        if (op == TileOperation::StartParse) {
            parsing[key] = std::chrono::steady_clock::now();
        } else if (op == TileOperation::EndParse) {
            const auto found = parsing.find(key);
            if (found == parsing.end()) return;
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() -
                                                                         found->second)
                                  .count();
            (source == terrainSource ? terrainParses : otherParses).push_back(ms);
            parsing.erase(found);
        }
    }
};

void printParses(const char* name, std::vector<double> ms) {
    if (ms.empty()) {
        std::printf("%s parses: none\n", name);
        return;
    }
    std::ranges::sort(ms);
    std::printf("%s parses: %zu  ms start to end: mean %.2f  p50 %.2f  p90 %.2f  max %.2f\n",
                name,
                ms.size(),
                std::accumulate(ms.begin(), ms.end(), 0.0) / ms.size(),
                ms[ms.size() / 2],
                ms[ms.size() * 9 / 10],
                ms.back());
}

std::string readFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

std::string compact(const rapidjson::Value& value) {
    rapidjson::StringBuffer buffer;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
    value.Accept(writer);
    return buffer.GetString();
}

} // namespace

int main(int argc, char* argv[]) {
    args::ArgumentParser parser("Pans a continuously rendered map and prints the frame times");
    args::HelpFlag help(parser, "help", "Display this help menu", {"help"});
    args::ValueFlag<std::string> testValue(parser, "file", "Render test style.json", {"test"});
    args::ValueFlag<std::string> cacheValue(parser, "file", "Tile cache database", {"cache"});
    args::ValueFlag<std::string> modelsValue(parser, "file", "Object model pack", {"models"});
    args::ValueFlag<double> zoomValue(parser, "number", "Zoom", {"zoom"});
    args::ValueFlag<double> pitchValue(parser, "degrees", "Pitch", {"pitch"});
    args::ValueFlag<int> framesValue(parser, "number", "Frames to pan", {"frames"});
    args::ValueFlag<double> stepValue(parser, "pixels", "Pixels panned a frame", {"step"});
    args::ValueFlag<std::string> cameraValue(
        parser, "pan|follow|fly", "pan: drag east and west; follow: a jump every frame along a loop, turning to face "
        "its way, as guidance does; fly: a flight to the next point of the loop every two seconds; zoom: from "
        "--zoom-from to --zoom over the frames, as a pinch does",
        {"camera"});
    args::ValueFlag<double> zoomFromValue(parser, "number", "Zoom the zoom camera starts at", {"zoom-from"});
    args::ValueFlag<std::string> zoomPathValue(
        parser, "z,z,...", "Zooms the zoom camera passes through after --zoom-from, --frames each", {"zoom-path"});
    args::ValueFlag<int> hotFramesValue(
        parser, "frames", "Run this many frames at battery quality and the performance load mode, as the apps do when the device is hot, then go back", {"hot-frames"});
    args::ValueFlag<double> panAfterValue(parser, "pixels", "Pan the zoom camera this far east at the end", {"pan-after"});
    args::ValueFlag<std::string> loadModeValue(
        parser, "quality|balanced|performance", "Terrain load mode (the apps use balanced)", {"load-mode"});
    args::ValueFlag<std::string> qualityValue(parser, "high|balanced|battery", "Render quality", {"quality"});
    args::ValueFlag<double> yearValue(parser, "0-1", "Plants follow the year, standing at this point of it", {"year"});
    args::ValueFlag<double> latValue(parser, "degrees", "Centre latitude", {"lat"});
    args::ValueFlag<double> lngValue(parser, "degrees", "Centre longitude", {"lng"});
    args::Flag onlineFlag(parser, "online", "Fetch tiles the cache lacks", {"online"});
    args::Flag noShadingFlag(parser, "no-shading", "Leave the scene's shading off", {"no-shading"});
    args::Flag planFlag(parser, "plan", "Plan view: a 0.5° field of view and the plan clip planes", {"plan"});
    args::ValueFlag<double> paddingValue(parser, "pixels", "Bottom padding", {"padding-bottom"});
    args::ValueFlag<int> resizeValue(parser, "pixels", "Change the map's height after it has settled", {"resize-late"});
    args::Flag padLateFlag(parser, "pad-late", "Set the padding after the map has settled", {"pad-late"});
    args::ValueFlag<std::string> stillValue(parser, "file", "Write the settled frame as a PNG instead of panning",
                                            {"still"});
    args::ValueFlag<std::string> samplesValue(
        parser, "file", "Write the stacks of every 97th map-thread allocation while panning", {"allocation-samples"});
    try {
        parser.ParseCLI(argc, argv);
    } catch (const args::Help&) {
        std::cout << parser;
        return 0;
    } catch (const args::Error& e) {
        std::cerr << e.what() << "\n" << parser;
        return 1;
    }
    if (!testValue || !cacheValue) {
        std::cerr << parser;
        return 1;
    }
    const int frames = framesValue ? args::get(framesValue) : 300;
    const double step = stepValue ? args::get(stepValue) : 4;
    const std::string camera = cameraValue ? args::get(cameraValue) : "pan";
    if (camera != "pan" && camera != "follow" && camera != "fly" && camera != "zoom") {
        std::cerr << parser;
        return 1;
    }

    util::RunLoop loop;
    if (!onlineFlag) NetworkStatus::Set(NetworkStatus::Status::Offline);
    rapidjson::Document style;
    style.Parse(readFile(args::get(testValue)).c_str());
    const auto& test = style["metadata"]["test"];
    const Size size{test["width"].GetUint(), test["height"].GetUint()};
    const auto ratio = test.HasMember("pixelRatio") ? test["pixelRatio"].GetFloat() : 1.0f;

    Frames observer;
    if (style.HasMember("terrain") && style["terrain"].HasMember("source")) {
        observer.terrainSource = style["terrain"]["source"].GetString();
    }
    HeadlessFrontend frontend(size, ratio);
    Map map(frontend,
            observer,
            MapOptions().withMapMode(MapMode::Continuous).withSize(size).withPixelRatio(ratio),
            ResourceOptions().withCachePath(args::get(cacheValue)).withAssetPath("."));

    for (const auto& op : test["operations"].GetArray()) {
        const std::string name = op[0].GetString();
        if (name == "setCenterClampedToGround") {
            map.setCenterClampedToGround(op[1].GetBool());
        } else if (name == "setObjects" && modelsValue) {
            ObjectOptions options;
            options.models = std::make_shared<std::string>(readFile(args::get(modelsValue)));
            if (yearValue) {
                options.seasons = true;
                options.year = args::get(yearValue);
            }
            map.setObjects(options);
        } else if (name == "setLandmarks") {
            LandmarkOptions options;
            options.sourceID = op[1]["sourceID"].GetString();
            options.sourceLayer = op[1]["sourceLayer"].GetString();
            map.setLandmarks(options);
        } else if (name == "setDecks") {
            DeckOptions options;
            options.detailSourceID = op[1]["detailSourceID"].GetString();
            options.deckSourceLayer = op[1]["deckSourceLayer"].GetString();
            map.setDecks(options);
        } else if (name == "setShading" && !noShadingFlag) {
            map.setShading(shading::shadingFromJSON(compact(op[1])));
        }
    }
    if (loadModeValue) {
        const auto mode = args::get(loadModeValue);
        map.setTerrainLoadMode(mode == "balanced"      ? TerrainLoadMode::Balanced
                               : mode == "performance" ? TerrainLoadMode::Performance
                                                       : TerrainLoadMode::Quality);
    }
    if (qualityValue) {
        const auto quality = args::get(qualityValue);
        map.setRenderQuality(quality == "balanced"  ? RenderQuality::Balanced
                             : quality == "battery" ? RenderQuality::Battery
                                                    : RenderQuality::High);
    }
    style["metadata"].SetObject();
    map.getStyle().loadJSON(compact(style));
    map.jumpTo(CameraOptions()
                   .withZoom(camera == "zoom" && zoomFromValue ? args::get(zoomFromValue)
                             : zoomValue                       ? args::get(zoomValue)
                                                               : 17)
                   .withPitch(pitchValue ? args::get(pitchValue) : 60));
    if (latValue && lngValue) map.jumpTo(CameraOptions().withCenter(LatLng{args::get(latValue), args::get(lngValue)}));
    if (planFlag) {
        // The web's plan-view.ts: the clip planes at half and twice the camera's distance at that field of view
        constexpr double fov = 0.5;
        const double distance = 0.5 * size.height / std::tan(fov * M_PI / 360);
        map.setFieldOfView(fov);
        map.setNearFarZ(NearFarZ{.nearZ = 0.5 * distance, .farZ = 2 * distance});
    }
    const auto pad = [&] {
        if (paddingValue) map.jumpTo(CameraOptions().withPadding(EdgeInsets{0, 0, args::get(paddingValue), 0}));
    };
    if (!padLateFlag) pad();

    const auto runFor = [&](std::chrono::milliseconds duration) {
        const auto until = std::chrono::steady_clock::now() + duration;
        while (std::chrono::steady_clock::now() < until) loop.runOnce();
    };
    const auto settle = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (!observer.loaded && std::chrono::steady_clock::now() < settle) loop.runOnce();
    runFor(std::chrono::seconds(3));
    const double startZoom = *map.getCameraOptions().zoom;
    const double endZoom = zoomValue ? args::get(zoomValue) : 17;
    const auto zoomAt = [&](int frame) {
        return startZoom + (endZoom - startZoom) * std::min(1.0, (frame + 1.0) / frames);
    };
    if (stillValue && camera == "zoom") {
        std::vector<double> stops{endZoom};
        if (zoomPathValue) {
            stops.clear();
            std::stringstream path(args::get(zoomPathValue));
            for (std::string stop; std::getline(path, stop, ',');) stops.push_back(std::stod(stop));
        }
        const auto drawFrame = [&] {
            const int before = observer.drawn;
            while (observer.drawn == before) loop.runOnce();
        };
        map.setGestureInProgress(true);
        double from = startZoom;
        for (const double to : stops) {
            for (int i = 0; i < frames; i++) {
                map.jumpTo(CameraOptions().withZoom(from + (to - from) * (i + 1.0) / frames));
                drawFrame();
            }
            from = to;
        }
        if (hotFramesValue) {
            const auto quality = map.getRenderQuality();
            const auto mode = map.getTerrainLoadMode();
            map.setRenderQuality(RenderQuality::Battery);
            map.setTerrainLoadMode(TerrainLoadMode::Performance);
            for (int i = 0; i < args::get(hotFramesValue); i++) {
                map.triggerRepaint();
                drawFrame();
            }
            map.setRenderQuality(quality);
            map.setTerrainLoadMode(mode);
        }
        if (panAfterValue) {
            for (int i = 0; i < frames; i++) {
                map.moveBy({-args::get(panAfterValue) / frames, 0});
                drawFrame();
            }
        }
        map.setGestureInProgress(false);
    }
    if (stillValue) {
        if (padLateFlag) pad();
        if (resizeValue) {
            const Size resized{size.width, static_cast<uint32_t>(args::get(resizeValue))};
            frontend.setSize(resized);
            map.setSize(resized);
        }
        runFor(std::chrono::seconds(3));
        map.triggerRepaint();
        runFor(std::chrono::milliseconds(300));
        const auto still = map.getCameraOptions();
        std::printf("still: zoom %.2f  centre %.5f, %.5f  pitch %.1f  altitude %.1f\n",
                    *still.zoom,
                    still.center->latitude(),
                    still.center->longitude(),
                    *still.pitch,
                    still.centerAltitude.value_or(0));
        gfx::BackendScope scope{*frontend.getBackend()};
        std::ofstream(args::get(stillValue), std::ios::binary) << encodePNG(frontend.readStillImage());
        return 0;
    }

    std::vector<double> times, gpu;
    times.reserve(frames);
    gpu.reserve(frames);
    std::vector<uint64_t> allocations;
    allocations.reserve(frames);
    std::array<double, gfx::gpuPassCount> passes{};
    int timedFrames = 0;
    std::FILE* samples = samplesValue ? std::fopen(args::get(samplesValue).c_str(), "w") : nullptr;
    test::sampleThreadAllocations(samples, 97);
    const auto origin = *map.getCameraOptions().center;
    const double zoom = *map.getCameraOptions().zoom;
    // A loop about 600 m across, so the camera stays over the cached tiles; a lap in 1,200 frames
    const auto onLoop = [&](double frame) {
        const double angle = frame / 1200 * 2 * M_PI;
        const double metres = 300 / 111320.0;
        return LatLng{origin.latitude() + metres * std::sin(angle),
                      origin.longitude() + metres * std::cos(angle) / std::cos(origin.latitude() * M_PI / 180)};
    };
    const auto vertexArraysAt = [&] {
        gfx::BackendScope scope{*frontend.getBackend()};
        return frontend.getBackend()->getContext().renderingStats().numVertexArraysCreated;
    };
    const auto vertexArraysBefore = vertexArraysAt();
    const auto statsNow = [&] {
        gfx::BackendScope scope{*frontend.getBackend()};
        return frontend.getBackend()->getContext().renderingStats();
    };
    const auto statsBefore = statsNow();
    auto vertexArraysMark = vertexArraysBefore;
    if (camera == "zoom") map.setGestureInProgress(true);
    observer.terrainParses.clear();
    observer.otherParses.clear();
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < frames; i++) {
        const auto allocationsBefore = test::threadAllocations();
        if (camera == "pan") {
            // East, then back west, so the pan stays over the cached tiles
            map.moveBy({(i / 100) % 2 ? step : -step, 0});
        } else if (camera == "follow") {
            map.jumpTo(CameraOptions()
                           .withCenter(onLoop(i))
                           .withBearing(90 - std::fmod(i * 360.0 / 1200, 360))
                           .withZoom(zoom + 0.25 * std::sin(i / 300.0)));
        } else if (camera == "zoom") {
            map.jumpTo(CameraOptions().withZoom(zoomAt(i)));
        } else if (i % 120 == 0) {
            map.flyTo(CameraOptions().withCenter(onLoop(i + 120)).withBearing(-i * 0.3),
                      AnimationOptions(std::chrono::milliseconds(1900)));
        } else {
            map.triggerRepaint();
        }
        const int before = observer.drawn;
        while (observer.drawn == before) loop.runOnce();
        allocations.push_back(test::threadAllocations() - allocationsBefore);
        times.push_back(frontend.getFrameTime() * 1000);
        gfx::BackendScope scope{*frontend.getBackend()};
        const auto& stats = frontend.getBackend()->getContext().renderingStats();
        if ((i + 1) % 1000 == 0) {
            std::printf("frame %d  vertex arrays made over the last 1000: %zu\n",
                        i + 1,
                        stats.numVertexArraysCreated - vertexArraysMark);
            vertexArraysMark = stats.numVertexArraysCreated;
        }
        if (stats.gpuFrameMs >= 0) {
            gpu.push_back(stats.gpuFrameMs);
            for (std::size_t p = 0; p < passes.size(); p++) passes[p] += std::max(0.0, stats.gpuPassMs[p]);
            timedFrames++;
        }
    }
    test::sampleThreadAllocations(nullptr, 0);
    if (samples) std::fclose(samples);
    const double wall = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();

    std::vector<double> sorted = times;
    std::ranges::sort(sorted);
    const auto at = [&](double share) {
        return sorted[std::min(sorted.size() - 1, static_cast<std::size_t>(share * sorted.size()))];
    };
    const double mean = std::accumulate(times.begin(), times.end(), 0.0) / times.size();
    std::printf("frames %d  render ms: mean %.2f  p50 %.2f  p90 %.2f  p99 %.2f  max %.2f  wall ms/frame %.2f\n",
                frames,
                mean,
                at(0.5),
                at(0.9),
                at(0.99),
                sorted.back(),
                wall / frames);
    std::printf("vertex arrays made: %.1f a frame\n",
                static_cast<double>(vertexArraysAt() - vertexArraysBefore) / frames);
    std::ranges::sort(allocations);
    std::printf("allocations a frame (map thread): mean %.0f  p50 %llu  p90 %llu\n",
                std::accumulate(allocations.begin(), allocations.end(), 0.0) / allocations.size(),
                static_cast<unsigned long long>(allocations[allocations.size() / 2]),
                static_cast<unsigned long long>(allocations[allocations.size() * 9 / 10]));
    const auto statsAfter = statsNow();
    const auto perFrame = [&](auto after, auto before) {
        return static_cast<double>(after - before) / frames;
    };
    std::printf("drawables built: %.2f a frame\n",
                perFrame(statsAfter.numDrawablesAdded, statsBefore.numDrawablesAdded));
    std::printf(
        "terrain cpu ms a frame: update %.3f  drapes %.3f | drape targets a frame: baked %.2f  made %.2f  reused "
        "%.2f\n",
        1000 * perFrame(statsAfter.terrainUpdateTime, statsBefore.terrainUpdateTime),
        1000 * perFrame(statsAfter.drapeTime, statsBefore.drapeTime),
        perFrame(statsAfter.numDrapeTargetsRendered, statsBefore.numDrapeTargetsRendered),
        perFrame(statsAfter.numDrapeTargetsCreated, statsBefore.numDrapeTargetsCreated),
        perFrame(statsAfter.numDrapeTargetsReused, statsBefore.numDrapeTargetsReused));
    if (timedFrames) {
        const char* names[] = {"3d", "terrain-depth", "shading", "targets", "opaque", "translucent"};
        std::printf("gpu ms: mean %.2f |", std::accumulate(gpu.begin(), gpu.end(), 0.0) / gpu.size());
        for (std::size_t p = 0; p < passes.size(); p++) std::printf(" %s %.2f", names[p], passes[p] / timedFrames);
        std::printf("\n");
    }
    printParses("terrain", observer.terrainParses);
    printParses("other", observer.otherParses);
    return 0;
}
