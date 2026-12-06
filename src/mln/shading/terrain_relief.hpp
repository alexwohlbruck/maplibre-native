#pragma once

#include <array>
#include <cstdint>

namespace mln {
namespace shading {

/// A terrain tile's relief shading: the light's unit direction in tile space (x east, y south, z up) with the
/// shading's strength in w, and the metres a tile unit spans with the light's intensity.
struct TerrainRelief {
    std::array<float, 4> light{0, 0, 1, 0};
    std::array<float, 2> scale{1, 0};
};

/// The relief of tile row `y` at zoom `z` under a light at `light` (the style light's cartesian position, already
/// turned with the camera when anchored to the viewport) of `intensity`. A strength of 0 or less shades nothing.
TerrainRelief terrainRelief(const std::array<float, 3>& light, float intensity, float strength, uint8_t z, uint32_t y);

} // namespace shading
} // namespace mln
