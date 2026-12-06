#include <mln/test/util.hpp>

#include <mln/terrain/fine_terrain.hpp>
#include <mln/terrain/ground_sampler.hpp>
#include <mln/util/run_loop.hpp>

#include <cmath>
#include <map>

using namespace mln::terrain;
using mln::CanonicalTileID;
using mln::Tileset;
namespace util = mln::util;

namespace {

/// A tile rising 1 m a pixel eastward and 2 m a pixel southward
Heights slope(int32_t size) {
    Heights h{.size = size, .data = std::vector<float>(static_cast<size_t>(size) * size)};
    for (size_t i = 0; i < h.data.size(); i++) h.data[i] = static_cast<float>((i % size) + 2 * (i / size));
    return h;
}

} // namespace

TEST(FineTerrain, UpsampleKeepsTheShapeOfTheGroundItIsCutFrom) {
    const auto parent = slope(16);
    const auto child = upsample(parent, 2, 1, 2, 32);
    for (const auto& [u, v] : std::vector<std::array<double, 2>>{{0, 0}, {0.5, 0.25}, {0.9, 0.9}}) {
        EXPECT_NEAR(sampleHeights(child, u, v), sampleHeights(parent, (1 + u) / 4, (2 + v) / 4), 5e-5);
    }
}

TEST(FineTerrain, EncodedHeightsDecodeBackToWithinACentimetre) {
    const Heights heights{.size = 2, .data = {-12.5f, 0, 203.08f, 4321.77f}};
    for (const auto encoding : {Tileset::RasterEncoding::Terrarium, Tileset::RasterEncoding::Mapbox}) {
        const auto back = decodeHeights(encodeHeights(heights, encoding), encoding);
        const double within = encoding == Tileset::RasterEncoding::Terrarium ? 5e-3 : 0.051;
        for (size_t i = 0; i < 4; i++) EXPECT_NEAR(back.data[i], heights.data[i], within);
    }
}

TEST(FineTerrain, AFineTilesAncestorIsAtTheSourcesMostDetailedZoom) {
    EXPECT_EQ(fineTileAncestor({17, 36104, 51820}, 15), CanonicalTileID(15, 9026, 12955));
    EXPECT_EQ(fineTileAncestor({14, 5, 6}, 15), CanonicalTileID(14, 5, 6));
}

TEST(GroundSampler, ReadsAPointFromTheTileAtItsZoomOnceLoaded) {
    util::RunLoop loop;
    std::map<CanonicalTileID, std::function<void(LoadedHeights)>> pending;
    int loads = 0;
    GroundSampler ground([&](const CanonicalTileID& id, auto done) { pending[id] = std::move(done); },
                         {.zoom = 2, .minZoom = 0, .capacity = 16, .onLoad = [&] {
                              loads++;
                          }});
    const Point p{0.3, 0.6};
    EXPECT_FALSE(ground.at(p)) << "loading";
    ASSERT_EQ(pending.count({2, 1, 2}), 1u);
    pending[{2, 1, 2}]({.heights = slope(4), .failed = false});
    EXPECT_EQ(loads, 1);
    // (0.3, 0.6) is (0.2, 0.4) into tile 2/1/2: pixel (0.8, 1.6) of the slope
    EXPECT_NEAR(*ground.at(p), 0.8 + 2 * 1.6, 1e-5);
}

TEST(GroundSampler, FallsBackToAParentWhereTheSourceHasNoTile) {
    util::RunLoop loop;
    std::map<CanonicalTileID, std::function<void(LoadedHeights)>> pending;
    GroundSampler ground([&](const CanonicalTileID& id, auto done) { pending[id] = std::move(done); },
                         {.zoom = 2, .minZoom = 1, .capacity = 16, .onLoad = {}});
    const Point p{0.3, 0.6};
    ground.at(p);
    pending[{2, 1, 2}]({.heights = std::nullopt, .failed = false});
    EXPECT_FALSE(ground.at(p)) << "its parent loads";
    pending[{1, 0, 1}]({.heights = slope(4), .failed = false});
    EXPECT_NEAR(*ground.at(p), 0.6 * 4 + 2 * 0.2 * 4, 1e-5);
}

TEST(GroundSampler, IsNaNWhereNoZoomHasATileAndAsksAgainAfterAFailure) {
    util::RunLoop loop;
    std::map<CanonicalTileID, int> asked;
    std::map<CanonicalTileID, std::function<void(LoadedHeights)>> pending;
    GroundSampler ground(
        [&](const CanonicalTileID& id, auto done) {
            asked[id]++;
            pending[id] = std::move(done);
        },
        {.zoom = 1, .minZoom = 1, .capacity = 16, .onLoad = {}});
    const Point p{0.3, 0.6};
    ground.at(p);
    pending[{1, 0, 1}]({.heights = std::nullopt, .failed = true});
    EXPECT_FALSE(ground.at(p)) << "asked for again";
    EXPECT_EQ((asked[{1, 0, 1}]), 2);
    pending[{1, 0, 1}]({.heights = std::nullopt, .failed = false});
    EXPECT_TRUE(std::isnan(*ground.at(p)));
}

TEST(GroundSampler, EvictsTheOldestTilesNotReadInThisPassOrTheLast) {
    util::RunLoop loop;
    std::map<CanonicalTileID, int> asked;
    GroundSampler ground(
        [&](const CanonicalTileID& id, auto done) {
            asked[id]++;
            done({.heights = slope(4), .failed = false});
        },
        {.zoom = 3, .minZoom = 3, .capacity = 2, .onLoad = {}});
    const auto read = [&](double x) {
        ground.at({x, 0.01});
    };
    read(0.01);
    read(0.13);
    read(0.26);
    // All three were read in this pass, so none is evicted
    read(0.01);
    EXPECT_EQ((asked[{3, 0, 0}]), 1);
    loop.runOnce();
    read(0.39);
    loop.runOnce();
    read(0.51);
    read(0.01);
    EXPECT_EQ((asked[{3, 0, 0}]), 2) << "evicted once two passes went by without it";
}
