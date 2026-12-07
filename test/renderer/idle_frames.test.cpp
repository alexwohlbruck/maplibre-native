#include <mln/test/util.hpp>

#include <mln/test/stub_file_source.hpp>
#include <mln/test/map_adapter.hpp>

#include <mln/gfx/headless_frontend.hpp>
#include <mln/map/camera.hpp>
#include <mln/map/decks.hpp>
#include <mln/map/landmarks.hpp>
#include <mln/map/map_observer.hpp>
#include <mln/map/map_options.hpp>
#include <mln/map/objects.hpp>
#include <mln/shading/shading_json.hpp>
#include <mln/style/style.hpp>
#include <mln/util/io.hpp>
#include <mln/util/run_loop.hpp>

#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

#include <chrono>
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

    explicit ContinuousScene(const std::string& test) {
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
        style.Parse(util::read_file("metrics/integration/render-tests/" + test + "/style.json").c_str());
        for (const auto& op : style["metadata"]["test"]["operations"].GetArray()) {
            const std::string name = op[0].GetString();
            if (name == "setObjects") {
                ObjectOptions options;
                options.models = fixture(op[1]["models"].GetString());
                options.reducedMotion = false;
                map.setObjects(options);
            } else if (name == "setLandmarks") {
                LandmarkOptions options;
                options.sourceID = op[1]["sourceID"].GetString();
                options.modelURL = op[1]["modelURL"].GetString();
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
