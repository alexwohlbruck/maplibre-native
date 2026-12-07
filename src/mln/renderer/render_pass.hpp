#pragma once

#include <mln/util/bitmask_operations.hpp>

#include <cstdint>

namespace mln {

enum class RenderPass : uint8_t {
    None = 0,
    Opaque = 1 << 0,
    Translucent = 1 << 1,
    Pass3D = 1 << 2,
    // An elevated line over the ground, drawn in the translucent pass once every 3D layer is in the depth buffer
    Overground = 1 << 3,
    // The parts of a line 3D features hide (`line-occlusion-opacity`), drawn once every 3D layer is in the depth buffer
    Occluded = 1 << 4,
};

// Defines whether the overdraw shaders should be used instead of the regular shaders.
enum class PaintMode : bool {
    Regular = false,
    Overdraw = true,
};

} // namespace mln
