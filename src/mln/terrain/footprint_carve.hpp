#pragma once

#include <mln/terrain/carving.hpp>

#include <optional>
#include <span>

namespace mln {
namespace terrain {

/// Left and right of a centreline, in metres
using Sides = std::array<double, 2>;

/// How steeply the ground banks up from a wall's shoulder, in metres per metre
constexpr double cutBank = 1;

/// A cut carved into the ground: its centreline, the floor along it and the top of each side's wall, in metres.
/// The floor reaches `inner` out on each side; past it the ground comes down to the wall's top, out to its
/// `shoulder`, and banks up from there to meet the ground by `outer`. A `fill` raises the ground instead, to its
/// floor, banking down past the shoulder.
struct Footprint {
    std::vector<Point> points;
    std::vector<double> floor;
    std::array<std::vector<double>, 2> top;
    Sides inner;
    Sides shoulder;
    Sides outer;
    bool fill;
    Bounds bounds;
};

Footprint footprint(std::vector<Point> points,
                    std::vector<double> floor,
                    std::array<std::vector<double>, 2> top,
                    Sides inner,
                    Sides shoulder,
                    Sides outer,
                    bool fill = false);

/// The height a point is carved to, or nullopt where the cut does not reach it
std::optional<double> carvedAt(const Footprint&, const Point&);

/// Bring a tile's ground to every footprint over it, lowering or filling; whether anything changed
bool carveTile(Elevation&, const CanonicalTileID&, std::span<const Footprint>);

CarvingPtr cutCarving(Footprint);

} // namespace terrain
} // namespace mln
