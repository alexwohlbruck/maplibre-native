#pragma once

#include <mln/decks/deck_surface.hpp>
#include <mln/decks/mesh_file.hpp>
#include <mln/decks/tile_pieces.hpp>

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

namespace mln {
namespace decks {

/// The decks drawn, as things stand on them: an immutable copy the renderer hands the map whenever the decks drawn
/// change, so `Map::deckSurfaceAt` and `Map::deckStandOn` never wait on the render side (the web's
/// `BakedBridgeLayer.surfaceAt`, `standOn`, `standing` and `footprints`). Only built while the decks cover.
class DeckSurfaceIndex {
public:
    struct Part {
        /// Keeps the mesh alive.
        std::shared_ptr<const TilePieces> owner;
        const DeckMesh* mesh;
    };

    DeckSurfaceIndex(std::vector<Part>, double exaggeration, uint64_t version);

    /// Metres up the highest deck surface over a point is drawn, or nullopt off every deck.
    std::optional<double> surfaceAt(double lng, double lat) const;
    /// Metres up the deck an object at a point stands on is drawn; a linear object (`along`, mercator east and south)
    /// only stands on a deck it runs with, and a low deck's way under it keeps what is beside the way on the ground.
    std::optional<double> standOn(double lng, double lat, std::optional<std::array<double, 2>> along = {}) const;
    /// Every deck drawn, each on the surface it stands on.
    std::vector<const Stand*> stands() const;

    uint64_t getVersion() const { return version; }
    double getExaggeration() const { return exaggeration; }

private:
    struct Indexed {
        Part part;
        std::optional<Bounds> bounds;
        std::vector<IndexedStand> stands;
    };

    std::vector<const Indexed*> partsNear(const Point&) const;
    double drawnAt(const StandHit&) const;

    std::vector<Indexed> parts;
    std::unordered_map<int64_t, std::vector<std::size_t>> cells;
    std::vector<std::size_t> anywhere;
    double exaggeration;
    uint64_t version;
};

} // namespace decks
} // namespace mln
