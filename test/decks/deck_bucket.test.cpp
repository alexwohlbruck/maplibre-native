#include <mln/test/util.hpp>

#include <mln/annotation/annotation_manager.hpp>
#include <mln/renderer/image_manager.hpp>
#include <mln/test/vector_tile_test.hpp>
#include <mln/text/glyph_manager.hpp>

#include <mln/decks/deck_tile.hpp>
#include <mln/renderer/buckets/deck_bucket.hpp>
#include <mln/renderer/tile_render_data.hpp>
#include <mln/style/layers/deck_layer_impl.hpp>
#include <mln/tile/vector_mvt_tile.hpp>
#include <mln/util/io.hpp>

#include <protozero/pbf_writer.hpp>

#include <span>

using namespace mln;

namespace {

struct Listing {
    std::string id;
    std::string mesh;
};

/// A vector tile with a `bridge_decks` layer listing `decks` (none: no layer), then the deck field holding `payload`.
std::string vectorTile(const std::vector<Listing>& decks, const std::string& payload) {
    std::string out;
    protozero::pbf_writer tile(out);
    if (!decks.empty()) {
        std::string layerBytes;
        protozero::pbf_writer layer(layerBytes);
        layer.add_uint32(15, 2);
        layer.add_string(1, "bridge_decks");
        std::vector<std::string> values;
        for (const auto& deck : decks) {
            std::string featureBytes;
            protozero::pbf_writer feature(featureBytes);
            const uint32_t id = static_cast<uint32_t>(values.size());
            values.push_back(deck.id);
            values.push_back(deck.mesh);
            const std::vector<uint32_t> tags = deck.mesh.empty() ? std::vector<uint32_t>{0, id}
                                                                 : std::vector<uint32_t>{0, id, 1, id + 1};
            feature.add_packed_uint32(2, tags.begin(), tags.end());
            feature.add_enum(3, 1);
            const std::vector<uint32_t> geometry{9, 20, 20};
            feature.add_packed_uint32(4, geometry.begin(), geometry.end());
            layer.add_message(2, featureBytes);
        }
        layer.add_string(3, "id");
        layer.add_string(3, "mesh");
        for (const auto& value : values) {
            std::string valueBytes;
            protozero::pbf_writer(valueBytes).add_string(1, value);
            layer.add_message(4, valueBytes);
        }
        layer.add_uint32(5, 4096);
        tile.add_message(3, layerBytes);
    }
    if (!payload.empty()) tile.add_bytes(decks::deckTileField, payload);
    return out;
}

/// The deck pieces of the fixture tile holding two copies of the arched bridge.
std::string twoPieces() {
    const std::string tile = util::read_file("test/fixtures/parchment/decks/two-pieces.mvt");
    const auto payload = decks::deckField(std::span(reinterpret_cast<const uint8_t*>(tile.data()), tile.size()));
    return {reinterpret_cast<const char*>(payload->data()), payload->size()};
}

const std::string bakedMesh = std::string(64, 'c') + ".brm";

class DeckTileTest {
public:
    VectorTileTest test;
    Immutable<style::DeckLayer::Impl> impl = [] {
        auto layer = makeMutable<style::DeckLayer::Impl>("decks", "detail");
        layer->sourceLayer = "bridge_decks";
        return Immutable<style::DeckLayer::Impl>(std::move(layer));
    }();
    Immutable<style::LayerProperties> properties = makeMutable<style::DeckLayerProperties>(impl);

    /// The deck bucket a tile parses from `data`, or null when it makes none.
    std::shared_ptr<const DeckBucket> parse(const std::shared_ptr<const std::string>& data,
                                            OverscaledTileID id = OverscaledTileID(14, 0, 0)) {
        TileParameters parameters = test.tileParameters;
        parameters.isUpdateSynchronous = true;
        VectorMVTTile tile(id, "detail", parameters, test.tileset);
        tile.setLayers({properties}, parameters.globalState);
        tile.setData(data);
        while (!tile.isComplete()) test.loop.runOnce();
        const auto renderData = tile.createRenderData();
        const LayerRenderData* layerData = renderData->getLayerRenderData(*impl);
        return layerData ? std::static_pointer_cast<const DeckBucket>(layerData->bucket) : nullptr;
    }
};

} // namespace

TEST(DeckBucket, ReadsThePiecesOfATileWithoutTheDecksSourceLayer) {
    DeckTileTest test;
    const auto bucket = test.parse(std::make_shared<std::string>(vectorTile({}, twoPieces())));
    ASSERT_TRUE(bucket);
    ASSERT_TRUE(bucket->pieces);
    EXPECT_FALSE(bucket->pieces->error);
    ASSERT_EQ(bucket->pieces->tile.pieces.size(), 2u);
    EXPECT_EQ(bucket->pieces->tile.pieces[0].mesh.indices.size(), 276u);
    EXPECT_TRUE(bucket->missing.empty());
}

TEST(DeckBucket, RecordsTheListedDecksThatHaveNoMesh) {
    DeckTileTest test;
    const auto data = std::make_shared<std::string>(vectorTile({{.id = "1", .mesh = bakedMesh},
                                                                {.id = "2", .mesh = ""},
                                                                {.id = "3", .mesh = "../secret"},
                                                                {.id = "4", .mesh = ""},
                                                                {.id = "4", .mesh = bakedMesh}},
                                                               twoPieces()));
    const auto bucket = test.parse(data);
    ASSERT_TRUE(bucket);
    EXPECT_EQ(bucket->missing, (std::vector<std::string>{"2", "3"}));
    EXPECT_EQ(bucket->pieces->tile.pieces.size(), 2u);
}

TEST(DeckBucket, ATileWithoutDecksMakesNoBucket) {
    DeckTileTest test;
    EXPECT_FALSE(test.parse(std::make_shared<std::string>(vectorTile({}, ""))));
    EXPECT_FALSE(test.parse(std::make_shared<std::string>(vectorTile({{.id = "1", .mesh = bakedMesh}}, ""))));
}

TEST(DeckBucket, KeepsAPayloadItCannotReadAsAnError) {
    DeckTileTest test;
    std::string payload = twoPieces();
    payload.resize(payload.size() - 100);
    const auto bucket = test.parse(std::make_shared<std::string>(vectorTile({}, payload)));
    ASSERT_TRUE(bucket && bucket->pieces);
    EXPECT_TRUE(bucket->pieces->tile.pieces.empty());
    EXPECT_EQ(bucket->pieces->error, "Invalid deck tile header");
}

TEST(DeckBucket, TilesReadFromTheSameBytesShareTheirPieces) {
    DeckTileTest test;
    const auto data = std::make_shared<std::string>(vectorTile({}, twoPieces()));
    const auto first = test.parse(data, OverscaledTileID(16, 0, 14, 0, 0));
    const auto overscaled = test.parse(data, OverscaledTileID(17, 0, 14, 0, 0));
    ASSERT_TRUE(first && overscaled);
    EXPECT_EQ(first->pieces, overscaled->pieces);

    const auto copy = test.parse(std::make_shared<std::string>(*data));
    EXPECT_NE(copy->pieces, first->pieces);
}
