#pragma once

#include <mln/decks/mesh_file.hpp>
#include <mln/terrain/carving.hpp>

#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace mln {
namespace decks {

/// The road bed past a deck's end where its road carries on along the ground (the web's `beds.ts`): flat across the
/// road, starting at the deck's height and easing to the natural ground at no more than `grade`, banked down beside it.

/// Metres the bed reaches past its end at most, and level beyond the road's edges; the steepest it climbs or falls per
/// metre to the ground; how far its banks reach, and how steep they are beside it and back under the deck.
struct BedReach {
    double reach;
    double grade;
    double shoulder;
    double bankOut;
    double bank;
    double under;
};
inline constexpr BedReach bedReach{
    .reach = 150, .grade = 0.06, .shoulder = 3, .bankOut = 15, .bank = 0.2, .under = 0.5};

/// A bed: its deck end, the unit direction out along the road, the road's half width, and its height at each metre out.
struct Bed {
    std::string key;
    Point at;
    Point out;
    double half;
    std::vector<double> profile;
    Bounds bounds;
    /// The box round every point the bed holds, as `footprintOf` gives it.
    Bounds footprint;
};

/// The natural ground at a point: nullopt while it is not loaded, NaN where there is no data.
using NaturalGround = std::function<std::optional<double>(const Point&)>;

/// The bed past each end of these road decks that meets a way on the ground; a bed whose ground has not loaded is left
/// out.
std::vector<Bed> bedsOf(std::span<const Stand* const>, const NaturalGround& natural);

/// The box round every point a bed holds, from its end, direction, half width and profile.
Bounds footprintOf(const Bed&);

/// The bed's height at a point, the ground there being `ground`; nullopt off the bed.
std::optional<double> bedHeight(const Bed&, const Point&, double ground);

/// The bed nearest its line among those holding a point, as the ground there; nullopt where none does.
std::optional<double> onBeds(std::span<const Bed>, const Point&, double ground);

/// Carve the beds holding a tile's pixels into it, within `bounds`; whether anything changed.
bool bedTile(terrain::Elevation&, const CanonicalTileID&, const Bounds&, const std::vector<Bed>&);

/// Bed `i` as a carving: its bounds, carving with every bed so where beds meet each tile is carved alike.
terrain::CarvingPtr bedCarving(std::shared_ptr<const std::vector<Bed>> beds, std::size_t i);

} // namespace decks
} // namespace mln
