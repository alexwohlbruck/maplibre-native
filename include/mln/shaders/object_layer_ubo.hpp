#pragma once

#include <mln/shaders/shader_defines.hpp>

#include <array>

namespace mln {
namespace shaders {

/// What every object drawn in a frame shares.
struct alignas(16) ObjectPropsUBO {
    /*   0 */ std::array<float, 16> matrix;    // clip from the layer's frame: mercator units about the origin
    /*  64 */ std::array<float, 16> sun_light; // the sun's shadow-map clip from the layer's frame
    /* 128 */ std::array<float, 16> light_uv;  // the lamplight's texture coordinates from the layer's frame
    /* 192 */ std::array<float, 4> lighting;     // direction toward the light, xyz; ambient, w
    /* 208 */ std::array<float, 4> clock;      // flutter time, seconds now, the plants' year, mercator units a metre
    /* 224 */ std::array<float, 4> shadow;     // shadow colour, rgb; shadow alpha, w
    /* 240 */ std::array<float, 4> flags;      // opacity, sun shadows on, lamplight strength, unused
    /* 256 */
};
static_assert(sizeof(ObjectPropsUBO) == 16 * 16);

/// One part of a model, drawn for a batch of instances.
struct alignas(16) ObjectDrawableUBO {
    /*  0 */ std::array<float, 4> color;     // the role's colour, rgb; its first row in the season ramps or -1, w
    /* 16 */ std::array<float, 4> color_alt; // the colour a full tint moves toward, rgb; 1 for a sheer part, w
    /* 32 */ std::array<float, 4> crown;     // model y of the part's bottom and top, crown darkening; 1 for a lit lamp
    /* 48 */ std::array<float, 4> flutter;   // amplitude, held x, run; unused
    /* 64 */
};
static_assert(sizeof(ObjectDrawableUBO) == 4 * 16);

#if MLN_RENDER_BACKEND_VULKAN
#define objectEnumValue(packed, unpacked) unpacked
#else
#define objectEnumValue(packed, unpacked) packed
#endif

enum {
    idObjectPropsUBO = objectEnumValue(drawableReservedUBOCount, layerUBOStartId),
    idObjectShadingUBO,
    objectLayerUBOCount
};

enum {
    idObjectDrawableUBO = objectEnumValue(objectLayerUBOCount, drawableUBOStartId),
    objectUBOCount
};

enum {
    idObjectCastUBO = objectEnumValue(drawableReservedUBOCount, layerUBOStartId),
    objectCastUBOCount
};

#undef objectEnumValue

static_assert(objectUBOCount <= maxUBOCountPerShader);

enum {
    idObjectPositionVertexAttribute,
    idObjectNormalVertexAttribute,
    idObjectOffsetInstanceAttribute,
    idObjectShapeInstanceAttribute,
    idObjectLookInstanceAttribute,
    idObjectSlopeInstanceAttribute,
    idObjectLifeInstanceAttribute,
    objectAttributeCount
};
static_assert(objectAttributeCount <= maxAttributeCountPerShader);

enum {
    idObjectRampsTexture,
    idObjectSunShadowTexture,
    idObjectLightsTexture,
    objectTextureCount
};

/// An object batch drawn into a shading map: from the sun (depth), or from overhead (what closes in the ground).
struct alignas(16) ObjectCastUBO {
    /* 0 */ std::array<float, 16> matrix; // the map's clip from the layer's frame
    /* 64 */
};
static_assert(sizeof(ObjectCastUBO) == 4 * 16);


} // namespace shaders
} // namespace mln
