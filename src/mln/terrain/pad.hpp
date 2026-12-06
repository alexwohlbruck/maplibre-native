#pragma once

#include <mln/terrain/carving.hpp>

#include <optional>
#include <span>

namespace mln {
namespace terrain {

/// Ground levelled under an outline: a convex `ring` (open, in mercator units) levelled to `height`, flat `edge`
/// metres past it, banked back to the natural ground by `reach`
struct Pad {
    std::vector<Point> ring;
    double height;
    double edge;
    double reach;
    Bounds bounds;
};

Pad pad(std::vector<Point> ring, double height, double edge = 2);

/// The ground a pad leaves at a point whose natural ground is `ground`
double paddedAt(const Pad&, const Point&, double ground);

/// Points to sample a ring's ground at: its corners and a grid over its inside
std::vector<Point> padSamples(const std::vector<Point>& ring);

/// The height to level a pad to from the ground sampled over it; nullopt with nothing sampled
std::optional<double> padHeight(std::vector<double> samples);

/// Level a tile's ground under every pad over it; whether anything changed. Banks go first, so where pads meet each
/// keeps its floor flat.
bool carvePads(Elevation&, const CanonicalTileID&, std::span<const Pad>);

CarvingPtr padCarving(Pad);

} // namespace terrain
} // namespace mln
