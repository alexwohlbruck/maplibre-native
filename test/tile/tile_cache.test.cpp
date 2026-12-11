#include <mln/test/util.hpp>

#include <mln/tile/tile_cache.hpp>

#include <mln/gfx/headless_frontend.hpp>
#include <mln/map/camera.hpp>
#include <mln/map/map.hpp>
#include <mln/map/map_options.hpp>
#include <mln/style/layers/fill_layer.hpp>
#include <mln/test/fake_file_source.hpp>
#include <mln/test/map_adapter.hpp>
#include <mln/test/stub_file_source.hpp>
#include <mln/util/io.hpp>
#include <mln/tile/tile_loader_impl.hpp>
#include <mln/tile/vector_tile.hpp>
#include <mln/tile/vector_mvt_tile_data.hpp>

#include <mln/actor/scheduler.hpp>
#include <mln/annotation/annotation_manager.hpp>
#include <mln/geometry/feature_index.hpp>
#include <mln/map/transform.hpp>
#include <mln/renderer/buckets/symbol_bucket.hpp>
#include <mln/renderer/image_manager.hpp>
#include <mln/renderer/query.hpp>
#include <mln/renderer/tile_parameters.hpp>
#include <mln/style/layers/symbol_layer.hpp>
#include <mln/style/style.hpp>
#include <mln/test/vector_tile_test.hpp>
#include <mln/text/glyph_manager.hpp>
#include <mln/util/run_loop.hpp>
#include <mln/util/identity.hpp>

#include <memory>

using namespace mln;

namespace {

class VectorTileMock : public VectorTile {
public:
    VectorTileMock(const OverscaledTileID& id_,
                   std::string sourceID_,
                   const TileParameters& parameters,
                   const Tileset& tileset)
        : VectorTile(id_, std::move(sourceID_), parameters, tileset) {
        renderable = true;
    }

    void setData(const std::shared_ptr<const std::string>&) override {}

    util::SimpleIdentity uniqueId;
};

} // namespace

TEST(TileCache, Smoke) {
    VectorTileTest test;
    {
        TileCache cache(test.threadPool, 1);
        const OverscaledTileID id(0, 0, 0);
        auto tile = std::make_unique<VectorTileMock>(id, "source", test.tileParameters, test.tileset);

        cache.add(id, std::move(tile));
        EXPECT_TRUE(cache.has(id));
        cache.clear();
        EXPECT_FALSE(cache.has(id));
    }
}

TEST(TileCache, Issue15926) {
    VectorTileTest test;
    {
        TileCache cache(test.threadPool, 2);
        const OverscaledTileID id0(0, 0, 0);
        const OverscaledTileID id1(1, 0, 0);
        auto tile1 = std::make_unique<VectorTileMock>(id0, "source", test.tileParameters, test.tileset);
        auto tile2 = std::make_unique<VectorTileMock>(id0, "source", test.tileParameters, test.tileset);
        auto tile3 = std::make_unique<VectorTileMock>(id1, "source", test.tileParameters, test.tileset);
        auto tile4 = std::make_unique<VectorTileMock>(id0, "source", test.tileParameters, test.tileset);
        const auto tile1Id = tile1->uniqueId;

        // add
        cache.add(id0, std::move(tile1));
        EXPECT_TRUE(cache.has(id0));

        // adding a key already present doesn't replace the existing item
        cache.add(id0, std::move(tile2));
        EXPECT_EQ(tile1Id, static_cast<VectorTileMock*>(cache.get(id0))->uniqueId);

        // Evict on add
        cache.setSize(1);
        cache.add(id1, std::move(tile3));
        EXPECT_FALSE(cache.has(id0));
        EXPECT_TRUE(cache.has(id1));

        // Evict due to size limit change
        cache.setSize(2);
        cache.add(id0, std::move(tile4));
        EXPECT_TRUE(cache.has(id0));
        EXPECT_TRUE(cache.has(id1));
        cache.setSize(1);
        // older item should be evicted
        EXPECT_TRUE(cache.has(id0));
        EXPECT_FALSE(cache.has(id1));
    }
}

TEST(TileCache, KeptAcrossLayerRelayout) {
    util::RunLoop loop;
    HeadlessFrontend frontend({256, 256}, 1.0f);
    MapObserver observer;
    auto fileSource = std::make_shared<StubFileSource>(ResourceOptions::Default(), ClientOptions());

    const auto tileBytes = std::make_shared<const std::string>(util::read_file("test/fixtures/resources/vector.tile"));
    std::map<std::string, int> freshFetches;
    std::map<std::string, int> conditionalRevalidations;
    fileSource->response = [&](const Resource& resource) -> std::optional<Response> {
        Response response;
        if (resource.priorEtag && *resource.priorEtag == "v1") {
            conditionalRevalidations[resource.url]++;
            response.notModified = true;
            response.etag = "v1";
        } else {
            freshFetches[resource.url]++;
            response.data = tileBytes;
            response.etag = "v1";
        }
        return response;
    };

    MapAdapter map(frontend,
                   observer,
                   fileSource,
                   MapOptions().withMapMode(MapMode::Continuous).withSize(frontend.getSize()));
    map.getStyle().loadJSON(R"JSON({
        "version": 8,
        "sources": {
            "v": {
                "type": "vector",
                "tiles": ["https://example.test/{z}/{x}/{y}.pbf"],
                "minzoom": 0,
                "maxzoom": 14
            }
        },
        "layers": [
            {"id": "land", "type": "fill", "source": "v", "source-layer": "water", "paint": {"fill-color": "#0088ff"}}
        ]
    })JSON");

    const auto settle = [&] {
        frontend.renderOnce(map);
        while (!map.isFullyLoaded()) {
            loop.runOnce();
            frontend.renderOnce(map);
        }
    };
    // Load tile at center A.
    map.jumpTo(CameraOptions().withCenter(LatLng{0.0, 0.0}).withZoom(4.0));
    settle();
    const auto centerATiles = freshFetches;
    ASSERT_FALSE(centerATiles.empty());

    // Pan far away so center A's tiles move into the tile cache.
    map.jumpTo(CameraOptions().withCenter(LatLng{45.0, 90.0}).withZoom(4.0));
    settle();

    // Add a layer referencing the same source (triggers needsRelayout without changing source data).
    auto extra = std::make_unique<style::FillLayer>("extra", "v");
    extra->setSourceLayer("water");
    map.getStyle().addLayer(std::move(extra));
    settle();

    // Pan back to center A: cached tiles must survive relayout (revalidating with priorEtag rather than fresh fetch).
    map.jumpTo(CameraOptions().withCenter(LatLng{0.0, 0.0}).withZoom(4.0));
    settle();
    // A tile taken back from the cache draws at once and is revalidated after, so wait for the revalidations
    const auto revalidated = [&] {
        return std::ranges::all_of(centerATiles, [&](const auto& entry) {
            return entry.first.find("/4/") == std::string::npos || conditionalRevalidations[entry.first] >= 1;
        });
    };
    for (const auto deadline = Clock::now() + Seconds(5); !revalidated() && Clock::now() < deadline;) {
        loop.runOnce();
        frontend.renderOnce(map);
    }
    for (const auto& [url, count] : centerATiles) {
        EXPECT_EQ(freshFetches[url], count) << "cached tile was evicted and re-fetched fresh after relayout: " << url;
        if (url.find("/4/") != std::string::npos) {
            EXPECT_GE(conditionalRevalidations[url], 1) << "expected cached tile to return from TileCache: " << url;
        }
    }
}
