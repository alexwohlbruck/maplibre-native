#include <mln/test/util.hpp>
#include <mln/test/stub_file_source.hpp>
#include <mln/test/map_adapter.hpp>

#include <mln/gfx/backend_scope.hpp>
#include <mln/gfx/headless_frontend.hpp>
#include <mln/map/camera.hpp>
#include <mln/map/map_options.hpp>
#include <mln/style/style.hpp>
#include <mln/util/image.hpp>
#include <mln/util/run_loop.hpp>

#include <chrono>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <thread>

using namespace mln;

namespace {

// Answers cache-only requests with a miss, as the apps' database does for tiles it has not stored.
class CachingStubFileSource : public StubFileSource {
public:
    CachingStubFileSource()
        : StubFileSource(ResourceOptions::Default(), ClientOptions()) {}
    bool supportsCacheOnlyRequests() const override { return true; }
};

enum class Answer {
    Data,
    Stall,
    Fail
};

struct Color {
    uint8_t r, g, b;
};

constexpr Color coarse{128, 128, 128};
constexpr Color parent{0, 0, 255};
constexpr Color child{255, 0, 0};
constexpr int parentZoom = 3;
constexpr int childZoom = 4;

std::string solidTile(Color color) {
    PremultipliedImage image({256, 256});
    for (uint32_t i = 0; i < 256 * 256; ++i) {
        image.data[i * 4 + 0] = color.r;
        image.data[i * 4 + 1] = color.g;
        image.data[i * 4 + 2] = color.b;
        image.data[i * 4 + 3] = 255;
    }
    return encodePNG(image);
}

int zoomOf(const std::string& url) {
    int z = -1, x = 0, y = 0;
    std::sscanf(url.substr(url.rfind('/') + 1).c_str(), "%d-%d-%d.png", &z, &x, &y);
    return z;
}

// A raster source whose tiles are one colour a zoom: grey to zoom 2 (the prefetched tiles), blue at 3, red at 4.
struct ParentHoldTest {
    std::map<int, Answer> answers{{parentZoom, Answer::Data}, {childZoom, Answer::Data}};
    std::map<int, int> networkRequests;
    std::map<int, Resource::Priority> priorities;
    util::RunLoop loop;
    std::shared_ptr<CachingStubFileSource> fileSource = std::make_shared<CachingStubFileSource>();
    HeadlessFrontend frontend{
        {256, 256}, 1, gfx::HeadlessBackend::SwapBehaviour::NoFlush, gfx::ContextMode::Unique, std::nullopt, false};
    MapAdapter map{frontend,
                   MapObserver::nullObserver(),
                   fileSource,
                   MapOptions().withMapMode(MapMode::Continuous).withSize(frontend.getSize())};

    ParentHoldTest() {
        fileSource->tileResponse = [this](const Resource& resource) -> std::optional<Response> {
            Response res;
            if (resource.loadingMethod == Resource::LoadingMethod::CacheOnly) {
                res.error = std::make_unique<Response::Error>(Response::Error::Reason::NotFound, "not cached");
                return res;
            }
            const int z = zoomOf(resource.url);
            priorities.try_emplace(z, resource.priority);
            const auto answer = answers.contains(z) ? answers.at(z) : Answer::Data;
            if (answer == Answer::Stall) {
                return std::nullopt;
            }
            ++networkRequests[z];
            if (answer == Answer::Fail) {
                res.error = std::make_unique<Response::Error>(Response::Error::Reason::Connection, "timed out");
                return res;
            }
            res.data = std::make_shared<std::string>(
                solidTile(z == childZoom ? child : (z == parentZoom ? parent : coarse)));
            return res;
        };
        map.getStyle().loadJSON(R"STYLE({
          "version": 8,
          "sources": {
            "imagery": {"type": "raster", "tiles": ["http://example.com/{z}-{x}-{y}.png"], "tileSize": 512}
          },
          "layers": [
            {"id": "imagery", "type": "raster", "source": "imagery", "paint": {"raster-fade-duration": 0}}
          ]
        })STYLE");
    }

    void jumpTo(LatLng center, double zoom) { map.jumpTo(CameraOptions().withCenter(center).withZoom(zoom)); }

    PremultipliedImage oneFrame() {
        loop.runOnce();
        frontend.renderFrame();
        gfx::BackendScope guard{*frontend.getBackend()};
        return frontend.readStillImage();
    }

    static size_t pixelsOf(const PremultipliedImage& image, Color color) {
        size_t count = 0;
        for (size_t i = 0; i < image.bytes(); i += 4) {
            const auto near = [](uint8_t a, uint8_t b) {
                return std::abs(int(a) - int(b)) < 8;
            };
            count += near(image.data[i], color.r) && near(image.data[i + 1], color.g) &&
                             near(image.data[i + 2], color.b) && image.data[i + 3] > 250
                         ? 1
                         : 0;
        }
        return count;
    }

    // Frames for up to two seconds, until every pixel is the colour.
    ::testing::AssertionResult showsOnly(Color color) {
        PremultipliedImage image;
        for (int i = 0; i < 200; ++i) {
            image = oneFrame();
            if (pixelsOf(image, color) == image.bytes() / 4) return ::testing::AssertionSuccess();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return ::testing::AssertionFailure()
               << "of " << image.bytes() / 4 << " pixels, " << pixelsOf(image, child) << " child, "
               << pixelsOf(image, parent) << " parent, " << pixelsOf(image, coarse) << " zoom 0-2; requests "
               << [&] {
                      std::string out;
                      for (const auto& [z, n] : networkRequests) out += std::to_string(z) + ":" + std::to_string(n) + " ";
                      return out;
                  }();
    }

    // Frames for a while, whatever they show.
    void frames(int count) {
        for (int i = 0; i < count; ++i) {
            oneFrame();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
};

const LatLng here{10, 10};
const LatLng elsewhere{-50, -120};

} // namespace

// The child tiles never answer. Their parents are asked for and drawn, not the prefetched zoom-0 tile four levels up.
TEST(RasterParentHold, AStalledChildKeepsItsParentDrawn) {
    ParentHoldTest test;
    test.answers[childZoom] = Answer::Stall;
    test.jumpTo(here, childZoom);
    EXPECT_TRUE(test.showsOnly(parent));
}

// The parents were loading when the map zoomed in past them: they keep loading and are drawn when they arrive.
TEST(RasterParentHold, ZoomingInKeepsTheParentsLoading) {
    ParentHoldTest test;
    test.answers[parentZoom] = Answer::Stall;
    test.answers[childZoom] = Answer::Stall;
    test.jumpTo(here, parentZoom);
    test.frames(10);
    test.jumpTo(here, childZoom);
    test.frames(10);
    test.answers[parentZoom] = Answer::Data;
    EXPECT_TRUE(test.showsOnly(parent));
}

// A child that fails shows its parent, and is asked for again once it is back in view.
TEST(RasterParentHold, AFailedChildShowsItsParentAndIsAskedForAgain) {
    ParentHoldTest test;
    test.answers[childZoom] = Answer::Fail;
    test.jumpTo(here, childZoom);
    ASSERT_TRUE(test.showsOnly(parent));

    test.jumpTo(elsewhere, childZoom);
    test.frames(10);
    test.answers[childZoom] = Answer::Data;
    test.jumpTo(here, childZoom);
    EXPECT_TRUE(test.showsOnly(child));
}

// Platforms cap the requests in flight, and a slow imagery server keeps the tiles in view waiting their turn for long.
// A parent held for them stands in for several, so it is asked for ahead of them.
TEST(RasterParentHold, AHeldParentIsAskedForAheadOfTheTilesInView) {
    ParentHoldTest test;
    test.answers[childZoom] = Answer::Stall;
    test.jumpTo(here, childZoom);
    ASSERT_TRUE(test.showsOnly(parent));
    EXPECT_EQ(Resource::Priority::High, test.priorities.at(parentZoom));
    EXPECT_EQ(Resource::Priority::Regular, test.priorities.at(childZoom));
}
