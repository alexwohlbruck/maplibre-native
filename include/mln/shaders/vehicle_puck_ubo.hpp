#pragma once

#include <mln/shaders/shader_defines.hpp>

#include <array>

namespace mln {
namespace shaders {

/// One of the vehicle puck's drawables (VehiclePuckPass): its shadow, or the model.
struct alignas(16) VehiclePuckDrawableUBO {
    /*   0 */ std::array<float, 16> matrix; // clip from mercator units about the puck
    /*  64 */ std::array<float, 4> frame;   // cos and sin of the heading, mercator units per model metre, shadow
    /*  80 */ std::array<float, 4> paint;   // the paint in linear RGB, x y z
    /*  96 */ std::array<float, 4> light;   // the light's direction (east, north, up), x y z
    /* 112 */ std::array<float, 4> size;    // the shadow's half width and half length in model metres, x y
    /* 128 */
};
static_assert(sizeof(VehiclePuckDrawableUBO) == 8 * 16);

#if MLN_RENDER_BACKEND_VULKAN
#define vehiclePuckEnumValue(packed, unpacked) unpacked
#else
#define vehiclePuckEnumValue(packed, unpacked) packed
#endif

enum {
    idVehiclePuckDrawableUBO = vehiclePuckEnumValue(drawableReservedUBOCount, drawableUBOStartId),
    vehiclePuckUBOCount
};

#undef vehiclePuckEnumValue

static_assert(vehiclePuckUBOCount <= maxUBOCountPerShader);

enum {
    idVehiclePuckPositionVertexAttribute,
    idVehiclePuckNormalVertexAttribute,
    idVehiclePuckColorVertexAttribute,
    idVehiclePuckPaintVertexAttribute,
    vehiclePuckVertexAttributeCount
};
static_assert(vehiclePuckVertexAttributeCount <= maxAttributeCountPerShader);

} // namespace shaders
} // namespace mln
