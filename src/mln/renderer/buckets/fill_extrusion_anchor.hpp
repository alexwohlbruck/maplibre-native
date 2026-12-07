#pragma once

#include <mln/tile/geometry_tile_data.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <optional>

namespace mln {
namespace fill_extrusion {

/// Metres a grounded roof clears the highest ground under it, under 3D terrain (`GROUND_CLEARANCE` in the shaders).
constexpr float groundClearance = 2.0f;

/// Metres an anchor's ground may move and still count as where it stood.
constexpr float anchorTolerance = 0.01f;

/// Where a polygon reads its ground under 3D terrain: one point every tile holding a piece of it agrees on, with the
/// reach of its footprint around that point packed into the low three bits of each coordinate (none when `center`).
/// Nullopt where the tile holding the centre of its bounds draws it instead.
std::optional<Point<int16_t>> terrainAnchor(const GeometryCollection& polygon, bool center);

/// The lowest and highest ground over an anchor's reach: at its point, and at the four corners around it.
std::array<float, 2> anchorElevation(int16_t x, int16_t y, const std::function<float(double, double)>& elevationAt);

} // namespace fill_extrusion
} // namespace mln
