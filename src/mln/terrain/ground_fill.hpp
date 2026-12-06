#pragma once

#include <mln/terrain/carving.hpp>

#include <functional>
#include <optional>

namespace mln {
namespace terrain {

/// Metres past what a model covers that are filled too: lidar blurs a podium's edge over a pixel or two
constexpr double fillMarginMetres = 2;

/// A model's plan coverage, in its own metres (glTF x east, z south)
struct Coverage {
    /// The plan bounding box
    double minX;
    double maxX;
    double minZ;
    double maxZ;
    /// Cell size, and how many there are each way from (minX, minZ)
    double cell;
    int32_t cols;
    int32_t rows;
    /// Covered cells, summed: entry (i, j) of (cols + 1) x (rows + 1) counts the covered cells in columns < i and
    /// rows < j
    std::vector<int32_t> sums;
};

/// Heights over a grid laid on the map: `inside` the cells filled, `heights` their surface in metres, and the ring
/// of bare ground round them it was spanned from (NaN elsewhere). `toCell` takes a mercator point to grid units
/// (cell centres at +0.5), row-major as [a, b, c, d, e, f] for i = a x + b y + c, j = d x + e y + f.
struct GroundFill {
    int32_t cols;
    int32_t rows;
    std::vector<uint8_t> inside;
    std::vector<float> heights;
    std::array<double, 6> toCell;
    Bounds bounds;
};

/// Reads the unfilled ground in metres at a mercator point: nullopt while its tile loads, NaN where there is none
using BareGround = std::function<std::optional<double>(const Point&)>;

/// The ground under a model, filled in from the ground round it: inside what the model covers the terrain comes
/// down to a smooth (harmonic) surface spanning the bare ground just outside. `toMap` takes a point of its plan
/// (model x, z) to mercator and `metres` is a model unit in metres. Nullopt while the ground round it loads, and
/// where nothing is covered.
std::optional<GroundFill> groundFill(const Coverage&,
                                     const std::function<Point(double x, double z)>& toMap,
                                     double metres,
                                     const BareGround& bare);

/// The fill's height at a mercator point, or nullopt where it does not reach
std::optional<double> fillAt(const GroundFill&, const Point&);

/// Bring a tile's ground down to a fill wherever it reaches; whether anything changed
bool fillTile(Elevation&, const CanonicalTileID&, const GroundFill&);

CarvingPtr fillCarving(GroundFill);

} // namespace terrain
} // namespace mln
