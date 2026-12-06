#pragma once

#include <mln/decks/mesh_file.hpp>

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace mln {
namespace decks {

/// The MVT `Tile` field Barrelman carries a detail tile's deck pieces in, when asked with `decks=1`.
constexpr uint32_t deckTileField = 20;

/// One deck's triangles that fall in a tile, with the stretch of its surface near it.
struct DeckPiece {
    std::string file;
    DeckMesh mesh;
};

/// A tile's pieces, and the decks in it Barrelman could not read.
struct DeckTile {
    std::vector<DeckPiece> pieces;
    std::vector<std::string> failed;
};

/// The deck payload of a vector tile, or none when it carries none. Walks only the tile's top-level fields; throws on a
/// truncated varint.
std::optional<std::span<const uint8_t>> deckField(std::span<const uint8_t> tile);

/// A deck payload's pieces: `BDT1`, a JSON header of each piece's deck mesh and length, then `BRM1` meshes 4-byte
/// aligned. Throws `std::runtime_error` on anything malformed.
DeckTile decodeDeckTile(std::span<const uint8_t> payload);

} // namespace decks
} // namespace mln
