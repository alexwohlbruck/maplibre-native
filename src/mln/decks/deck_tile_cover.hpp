#pragma once

#include <mln/decks/mesh_file.hpp>
#include <mln/tile/tile_id.hpp>

#include <functional>

namespace mln {
namespace decks {

/// The zooms Barrelman cuts deck pieces at.
inline constexpr uint8_t deckTileMinZoom = 14;
inline constexpr uint8_t deckTileMaxZoom = 16;

/// The deck-zoom tile a detail tile's pieces come from: itself, or its ancestor past the deck zooms.
CanonicalTileID deckTileOf(const CanonicalTileID&);

using HeldTile = std::function<bool(const CanonicalTileID&)>;

/// Whether a tile's whole area is drawn by tiles `held` says are ready: itself, an ancestor, or all its descendants.
bool coveredBy(const CanonicalTileID&, const HeldTile& held);

/// Whether all of a tile's area is covered by descendants that `held` says are ready to draw.
bool childrenDrawn(const CanonicalTileID&, const HeldTile& held);

/// A tile's bounds in mercator units.
Bounds tileBounds(const CanonicalTileID&);

inline bool meets(const Bounds& a, const Bounds& b) {
    return a.minX <= b.maxX && b.minX <= a.maxX && a.minY <= b.maxY && b.minY <= a.maxY;
}

} // namespace decks
} // namespace mln
