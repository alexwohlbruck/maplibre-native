#pragma once

#include <mln/shaders/shader_defines.hpp>

#include <array>

namespace mln {
namespace shaders {

/// The globe sky's one drawable (GlobeSkyPass); the shaders read the fields through the web's uniform names.
struct alignas(16) GlobeSkyDrawableUBO {
    /*   0 */ std::array<float, 16> inverse;  // GL clip space to unit-sphere positions
    /*  64 */ std::array<float, 16> galactic; // Earth-fixed to galactic, in the upper-left 3x3
    /* 128 */ std::array<float, 4> sun;       // sun direction, xyz; lighting, w
    /* 144 */ std::array<float, 4> moon;      // moon centre in Earth radii, xyz; visible, w
    /* 160 */ std::array<float, 4> night;     // night colour, xyz; night brightness, w
    /* 176 */ std::array<float, 4> blends;    // lights, galaxy, atmosphere, cloud
    /* 192 */ std::array<float, 4> params;    // ocean blend, moon blend, opacity, pixel ratio
    /* 208 */ std::array<float, 4> exposure;  // exposure, x
    /* 224 */
};
static_assert(sizeof(GlobeSkyDrawableUBO) == 14 * 16);

#if MLN_RENDER_BACKEND_VULKAN
#define globeSkyEnumValue(packed, unpacked) unpacked
#else
#define globeSkyEnumValue(packed, unpacked) packed
#endif

enum {
    idGlobeSkyDrawableUBO = globeSkyEnumValue(drawableReservedUBOCount, drawableUBOStartId),
    globeSkyUBOCount
};

#undef globeSkyEnumValue

static_assert(globeSkyUBOCount <= maxUBOCountPerShader);

enum {
    idGlobeSkyPosVertexAttribute,
    globeSkyVertexAttributeCount
};
static_assert(globeSkyVertexAttributeCount <= maxAttributeCountPerShader);

} // namespace shaders
} // namespace mln
