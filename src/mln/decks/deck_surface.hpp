#pragma once

#include <mln/decks/deck_geometry.hpp>
#include <mln/decks/mesh_file.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace mln {
namespace decks {

/// The web's `deck-surface.ts`: things laid on and stood on decks.

/// A point over a deck: which deck, how far off its centreline, its height there, and the segment beneath.
struct Hit {
    std::size_t deck;
    double distance;
    double z;
    std::size_t segment;
    double t;
};

inline constexpr double boxMin = 1;

/// Metres toward the eye a deck's surface is drawn where it lies on the ground, fading to none `fade` metres up.
struct Touchdown {
    double bias;
    double fade;
};
inline constexpr Touchdown touchdown{.bias = 1.5, .fade = 3};

/// Metres beside a way under a deck that are its, not the deck's.
inline constexpr double underSlack = 3;

/// A value kept per point of a deck (its bias, its ground), where a hit lies; 0 where the deck keeps none.
double atHit(const std::optional<std::vector<double>>& values, const Hit&);

/// The height of a deck's drawn top over a point, from the two triangles of its segment `i`; none outside both.
std::optional<double> topZ(const DeckSurface&, std::size_t i, const Point&);

/// Every deck segment by grid cell, grown by its deck's half width, as {deck, segment}.
struct SurfaceIndex {
    double cell;
    std::unordered_map<int64_t, std::vector<std::array<std::size_t, 2>>> cells;
};
SurfaceIndex surfaceIndex(const std::vector<const DeckSurface*>&);

struct OwnDeckOptions {
    bool across = false;
    bool centred = false;
};

/// Per line and ring, each point's height and the deck it was laid on; none off every deck.
struct OwnDeck {
    template <typename T>
    struct Split {
        std::vector<std::vector<T>> lines;
        std::vector<std::vector<T>> rings;
    };
    std::vector<std::vector<std::optional<double>>> lines;
    std::vector<std::vector<std::optional<double>>> rings;
    Split<std::optional<Hit>> under;
};

/// One mark's lines and rings lifted onto the deck it belongs to where decks cross or stack. `index` is
/// `surfaceIndex(surfaces)`.
OwnDeck onOwnDeck(const std::vector<std::vector<Point>>& lines,
                  const std::vector<std::vector<Point>>& rings,
                  const std::vector<const DeckSurface*>& surfaces,
                  const SurfaceIndex& index,
                  OwnDeckOptions options = {});

/// A deck to stand on, with its segments by cell and the farthest from its centreline a point can stand on it.
struct IndexedStand {
    const Chain* chain;
    const DeckSurface* surface;
    std::optional<SegmentIndex> index;
    double reach;
};
IndexedStand indexStand(const Stand&);

struct StandHit {
    double z;
    double height;
    double lift;
};

/// The deck an object at `p` stands on, from the deck whose centreline is nearest. A linear object (`along`, east and
/// south) only stands on a deck it runs with.
std::optional<StandHit> standing(std::span<const IndexedStand>,
                                 const Point& p,
                                 std::optional<std::array<double, 2>> along = std::nullopt);

/// Whether a linear object (`along`, east and south) runs with one of the ways, within `reach` metres of its edge.
bool runsWith(std::span<const UnderWay>, const Point& p, std::array<double, 2> along, double reach);

/// Whether an object over a deck is a way's under it: a linear one running with it, a point one beside it but not
/// over it.
bool underWay(std::span<const UnderWay>, const Point& p, std::optional<std::array<double, 2>> along = std::nullopt);

} // namespace decks
} // namespace mln
