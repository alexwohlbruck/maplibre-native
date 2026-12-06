#pragma once

#include <mln/decks/deck_tile.hpp>

#include <memory>
#include <optional>
#include <string>

namespace mln {
namespace decks {

/// A tile's deck payload as read: its pieces, or why they could not be read.
struct TilePieces {
    DeckTile tile;
    std::optional<std::string> error;
};

/// The deck pieces in a vector tile's bytes, or null when it carries none. Decoded once per bytes: every tile and
/// re-parse sharing them (overscaled tiles, a changed style) shares the pieces for as long as one of them holds them.
std::shared_ptr<const TilePieces> readTilePieces(const std::shared_ptr<const std::string>& data);

} // namespace decks
} // namespace mln
