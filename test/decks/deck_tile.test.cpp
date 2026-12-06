#include <mln/test/util.hpp>

#include <mln/decks/deck_tile.hpp>
#include <mln/util/io.hpp>
#include <mln/util/rapidjson.hpp>

#include <cstring>

using namespace mln;
using namespace mln::decks;

namespace {

const std::string fixtures = "test/fixtures/parchment/decks/";

std::vector<uint8_t> read(const std::string& file) {
    const std::string bytes = util::read_file(fixtures + file);
    return {bytes.begin(), bytes.end()};
}

/// The web decoder's reading of each fixture tile: where its payload lies, the files and failed decks it lists, and
/// the mesh fixture each piece is.
const JSDocument& golden() {
    static const JSDocument document = [] {
        JSDocument d;
        d.Parse(util::read_file(fixtures + "deck-tiles.json").c_str());
        return d;
    }();
    return document;
}

DeckTile decodeFixture(const std::string& name) {
    const auto tile = read(name + ".mvt");
    return decodeDeckTile(*deckField(tile));
}

bool sameMesh(const DeckMesh& a, const DeckMesh& b) {
    return a.version == b.version && a.indices == b.indices && a.vertices.size() == b.vertices.size() &&
           std::memcmp(a.vertices.data(), b.vertices.data(), a.vertices.size() * sizeof(DeckVertex)) == 0;
}

} // namespace

TEST(DeckTile, FindsTheDeckPiecesAfterATilesLayersAndNothingInATileWithoutThem) {
    for (const auto& [name, expected] : golden().GetObject()) {
        SCOPED_TRACE(name.GetString());
        const auto tile = read(std::string(name.GetString()) + ".mvt");
        const auto payload = deckField(tile);
        ASSERT_EQ(payload.has_value(), !expected.IsNull());
        if (!payload) continue;
        EXPECT_EQ(payload->data() - tile.data(), expected["payload"]["offset"].GetInt64());
        EXPECT_EQ(payload->size(), expected["payload"]["length"].GetUint64());
    }
}

TEST(DeckTile, DecodesEachPieceOfADeckTileAsAMeshOfItsOwn) {
    for (const auto& [name, expected] : golden().GetObject()) {
        if (expected.IsNull()) continue;
        SCOPED_TRACE(name.GetString());
        const DeckTile tile = decodeFixture(name.GetString());
        ASSERT_EQ(tile.pieces.size(), expected["files"].Size());
        for (rapidjson::SizeType i = 0; i < expected["files"].Size(); i++) {
            EXPECT_EQ(tile.pieces[i].file, expected["files"][i].GetString());
            const std::string mesh = expected["meshes"][i].GetString();
            const std::string bytes = util::read_file(fixtures + mesh + ".brm");
            const auto own = decodeMesh(std::span(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size()));
            EXPECT_TRUE(sameMesh(tile.pieces[i].mesh, own)) << mesh;
            EXPECT_EQ(tile.pieces[i].mesh.indices.size(), 276u);
        }
        ASSERT_EQ(tile.failed.size(), expected["failed"].Size());
        for (rapidjson::SizeType i = 0; i < expected["failed"].Size(); i++) {
            EXPECT_EQ(tile.failed[i], expected["failed"][i].GetString());
        }
    }
}

TEST(DeckTile, RejectsPayloadsItCannotRead) {
    const auto tile = read("two-pieces.mvt");
    std::vector<uint8_t> payload(deckField(tile)->begin(), deckField(tile)->end());

    auto wrongMagic = payload;
    wrongMagic[0] = 0;
    EXPECT_THROW(decodeDeckTile(wrongMagic), std::runtime_error);
    EXPECT_THROW(decodeDeckTile(std::span(payload).first(4)), std::runtime_error);

    // The pieces' bytes cut short of what the header lists.
    EXPECT_THROW(decodeDeckTile(std::span(payload).first(payload.size() - 100)), std::runtime_error);

    // A header that is not JSON.
    auto garbled = payload;
    garbled[8] = '!';
    EXPECT_THROW(decodeDeckTile(garbled), std::runtime_error);
}

TEST(DeckTile, ThrowsOnATruncatedVarint) {
    const std::vector<uint8_t> truncated{0xa2, 0x01, 0x80};
    EXPECT_THROW(deckField(truncated), std::runtime_error);
    EXPECT_FALSE(deckField(std::vector<uint8_t>{}).has_value());
}
