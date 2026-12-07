#pragma once

#include <mln/map/decks.hpp>
#include <mln/shaders/shader_defines.hpp>

#include <array>

namespace mln {
namespace shaders {

/// What every deck drawn in a frame shares.
struct alignas(16) DeckPropsUBO {
    /*   0 */ std::array<std::array<float, 4>, deckMaterials.size()> palette;
    /* 304 */ std::array<float, 4> deck_light; // direction, xyz; the light's intensity, w
    /* 320 */ std::array<float, 4> view;   // drawing buffer size, xy; street detail, z; the touchdown bias, w
    /* 336 */ std::array<float, 4> params; // min line px, exaggeration, relief strength, opacity
    /* 352 */
};
static_assert(sizeof(DeckPropsUBO) == 22 * 16);

/// One deck drawable: a part about its origin, in one of its passes.
struct alignas(16) DeckDrawableUBO {
    /*  0 */ std::array<float, 16> matrix;
    /* 64 */ std::array<float, 4> eye;   // the eye about the origin, xyz; mercator units a metre biases move, w
    /* 80 */ std::array<float, 4> flags; // metres travelled, lifted, clip-z bias, at the far plane
    /* 96 */ std::array<float, 16> sun_light;    // the sun's shadow-map clip from the part's frame
    /* 160 */ std::array<float, 16> occlusion_uv; // the ground occlusion's texture coordinates from the part's frame
    /* 224 */
};
static_assert(sizeof(DeckDrawableUBO) == 14 * 16);

/// A part drawn into the sun's shadow map.
struct alignas(16) DeckCastUBO {
    /*  0 */ std::array<float, 16> matrix; // the sun's clip from the part's frame
    /* 64 */ std::array<float, 4> params;  // exaggeration, lifted, unused, unused
    /* 80 */
};
static_assert(sizeof(DeckCastUBO) == 5 * 16);

#if MLN_RENDER_BACKEND_VULKAN
#define deckEnumValue(packed, unpacked) unpacked
#else
#define deckEnumValue(packed, unpacked) packed
#endif

enum {
    idDeckPropsUBO = deckEnumValue(drawableReservedUBOCount, layerUBOStartId),
    idDeckShadingUBO,
    deckLayerUBOCount
};

enum {
    idDeckDrawableUBO = deckEnumValue(deckLayerUBOCount, drawableUBOStartId),
    deckUBOCount
};

enum {
    idDeckCastUBO = deckEnumValue(drawableReservedUBOCount, drawableUBOStartId),
    deckCastUBOCount
};

#undef deckEnumValue

static_assert(deckUBOCount <= maxUBOCountPerShader);

enum {
    idDeckPositionVertexAttribute,
    idDeckNormalVertexAttribute,
    idDeckSlotsVertexAttribute,
    idDeckBiasVertexAttribute,
    idDeckSpreadVertexAttribute,
    idDeckLiftVertexAttribute,
    idDeckAlongVertexAttribute,
    deckVertexAttributeCount
};
static_assert(deckVertexAttributeCount <= maxAttributeCountPerShader);

enum {
    idDeckSunShadowTexture,
    idDeckOcclusionTexture,
    deckTextureCount
};

} // namespace shaders
} // namespace mln
