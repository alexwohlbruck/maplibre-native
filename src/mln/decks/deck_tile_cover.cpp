#include <mln/decks/deck_tile_cover.hpp>

#include <algorithm>
#include <cmath>

namespace mln {
namespace decks {

CanonicalTileID deckTileOf(const CanonicalTileID& id) {
    const uint8_t up = id.z > deckTileMaxZoom ? id.z - deckTileMaxZoom : 0;
    return {static_cast<uint8_t>(id.z - up), id.x >> up, id.y >> up};
}

bool coveredBy(const CanonicalTileID& id, const HeldTile& held) {
    if (held(id)) return true;
    for (auto tile = id; tile.z > deckTileMinZoom;) {
        tile = {static_cast<uint8_t>(tile.z - 1), tile.x >> 1, tile.y >> 1};
        if (held(tile)) return true;
    }
    return childrenDrawn(id, held);
}

bool childrenDrawn(const CanonicalTileID& id, const HeldTile& held) {
    if (id.z >= deckTileMaxZoom) return false;
    return std::ranges::all_of(id.children(),
                               [&](const CanonicalTileID& child) { return held(child) || childrenDrawn(child, held); });
}

Bounds tileBounds(const CanonicalTileID& id) {
    const double n = std::exp2(id.z);
    return {.minX = id.x / n, .minY = id.y / n, .maxX = (id.x + 1) / n, .maxY = (id.y + 1) / n};
}

} // namespace decks
} // namespace mln
