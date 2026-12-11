#pragma once

#include <mln/shaders/shader_defines.hpp>

#include <array>

namespace mln {
namespace shaders {

/// The sky's one drawable (SkyPass): GL JS's sky uniforms, the horizon in framebuffer pixels with y down.
struct alignas(16) SkyDrawableUBO {
    /*  0 */ std::array<float, 4> sky_color;     // premultiplied
    /* 16 */ std::array<float, 4> horizon_color; // premultiplied
    /* 32 */ std::array<float, 4> fog_color;     // premultiplied, below the horizon
    /* 48 */ std::array<float, 2> horizon;       // a point on the horizon
    /* 56 */ std::array<float, 2> horizon_normal; // up the sky, unit
    /* 64 */ float sky_horizon_blend;             // pixels over which the horizon colour turns into the sky's
    /* 68 */ float framebuffer_height;
    /* 72 */ float pad1;
    /* 76 */ float pad2;
    /* 80 */
};
static_assert(sizeof(SkyDrawableUBO) == 5 * 16);

#if MLN_RENDER_BACKEND_VULKAN
#define skyEnumValue(packed, unpacked) unpacked
#else
#define skyEnumValue(packed, unpacked) packed
#endif

enum {
    idSkyDrawableUBO = skyEnumValue(drawableReservedUBOCount, drawableUBOStartId),
    skyUBOCount
};

#undef skyEnumValue

static_assert(skyUBOCount <= maxUBOCountPerShader);

enum {
    idSkyPosVertexAttribute,
    skyVertexAttributeCount
};
static_assert(skyVertexAttributeCount <= maxAttributeCountPerShader);

} // namespace shaders
} // namespace mln
