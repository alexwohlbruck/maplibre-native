#pragma once

#include <mln/shaders/shader_defines.hpp>

#include <array>

namespace mln {
namespace shaders {

/// What every landmark drawn in a frame shares.
struct alignas(16) LandmarkPropsUBO {
    /*  0 */ std::array<float, 4> light;       // the style light's position, xyz; its intensity, w
    /* 16 */ std::array<float, 4> flavor;      // harmony floor, harmony neutral, the layer's opacity, night
    /* 32 */ std::array<float, 4> foliage_alt; // the bluer green foliage drifts toward, rgb; unused
    /* 48 */
};
static_assert(sizeof(LandmarkPropsUBO) == 3 * 16);

/// One batch of one placed model, for this frame.
struct alignas(16) LandmarkDrawableUBO {
    /*   0 */ std::array<float, 16> matrix;   // clip from the anchor's metres (east, south, up)
    /*  64 */ std::array<float, 16> sun;      // the sun's shadow-map clip from the anchor's metres
    /* 128 */ std::array<float, 16> light_uv; // the lamplight's texture coordinates from the anchor's metres
    /* 192 */ std::array<float, 16> node;     // the batch's moving node, in model space; the identity for the rest
    /* 256 */ std::array<float, 12> local;    // model to anchor metres: the axis swap, bearing and scale (mat3, columns)
    /* 304 */ std::array<float, 12> turn;     // the same, unscaled, for normals
    /* 352 */ std::array<float, 4> bounds;    // the footprint the ground was read over: min x, min z, max x, max z
    /* 368 */ std::array<float, 4> eye;       // the camera in anchor metres, xyz; the model's height in metres, w
    /* 384 */ std::array<float, 52> ground;   // the drawn ground over the origin on a 7 × 7 grid, model units
    /* 592 */ std::array<float, 4> place;     // ground at, floor, scale, crown share
    /* 608 */ std::array<float, 4> look;      // seed, harmony, lift, tone
    /* 624 */ std::array<float, 4> palette;   // the palette colour, rgb; 1 when the texture paints, w
    /* 640 */ std::array<float, 4> draw;      // panes, alpha cutoff (-1 none), opacity, 1 for the occlusion seed
    /* 656 */ std::array<float, 64> colors;   // the batch's materials by `a_material`: sRGB
    /* 912 */ std::array<float, 64> emissions; // linear, already scaled by intensity; the material's role in w
    /* 1168 */
};
static_assert(sizeof(LandmarkDrawableUBO) == 73 * 16);

/// A placement's door glows or sign halos.
struct alignas(16) LandmarkGlowUBO {
    /*  0 */ std::array<float, 16> matrix;
    /* 64 */ std::array<float, 12> local;
    /* 112 */ std::array<float, 4> glow; // entrance colour, rgb; opacity, w
    /* 128 */ std::array<float, 4> params; // 0 doors or 1 halos, radius, floor, unused
    /* 144 */
};
static_assert(sizeof(LandmarkGlowUBO) == 9 * 16);

#if MLN_RENDER_BACKEND_VULKAN
#define landmarkEnumValue(packed, unpacked) unpacked
#else
#define landmarkEnumValue(packed, unpacked) packed
#endif

enum {
    idLandmarkPropsUBO = landmarkEnumValue(drawableReservedUBOCount, layerUBOStartId),
    idLandmarkShadingUBO,
    landmarkLayerUBOCount
};

enum {
    idLandmarkDrawableUBO = landmarkEnumValue(landmarkLayerUBOCount, drawableUBOStartId),
    landmarkUBOCount
};

enum {
    idLandmarkGlowUBO = landmarkEnumValue(drawableReservedUBOCount, layerUBOStartId),
    landmarkGlowUBOCount
};

#undef landmarkEnumValue

static_assert(landmarkUBOCount <= maxUBOCountPerShader);

enum {
    idLandmarkPositionVertexAttribute,
    idLandmarkNormalVertexAttribute,
    idLandmarkUVVertexAttribute,
    idLandmarkMaterialVertexAttribute,
    idLandmarkFloodlightVertexAttribute,
    landmarkAttributeCount
};
static_assert(landmarkAttributeCount <= maxAttributeCountPerShader);

enum {
    idLandmarkCornerVertexAttribute,
    idLandmarkCentreInstanceAttribute,
    idLandmarkUInstanceAttribute,
    idLandmarkVInstanceAttribute,
    idLandmarkGlowInstanceAttribute,
    idLandmarkKindInstanceAttribute,
    landmarkGlowAttributeCount
};

enum {
    idLandmarkMaskTexture,
    idLandmarkSunShadowTexture,
    idLandmarkLightsTexture,
    landmarkTextureCount
};

} // namespace shaders
} // namespace mln
