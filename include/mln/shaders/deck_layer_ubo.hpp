#pragma once

#include <mln/map/decks.hpp>
#include <mln/shaders/shader_defines.hpp>

#include <array>

namespace mln {
namespace shaders {

/// What every deck drawn in a frame shares.
struct alignas(16) DeckPropsUBO {
    /*   0 */ std::array<std::array<float, 4>, deckMaterials.size()> palette;
    /* 304 */ std::array<float, 4> light;  // direction, xyz; the light's intensity, w
    /* 320 */ std::array<float, 4> tiles;  // decks::TileZoomFrame
    /* 336 */ std::array<float, 4> view;   // drawing buffer size, xy; street detail, z; its zoom, w
    /* 352 */ std::array<float, 4> params; // min line px, exaggeration, relief strength, opacity
    /* 368 */
};
static_assert(sizeof(DeckPropsUBO) == 23 * 16);

/// One deck drawable: a part about its origin, in one of its passes.
struct alignas(16) DeckDrawableUBO {
    /*  0 */ std::array<float, 16> matrix;
    /* 64 */ std::array<float, 4> eye;   // the eye about the origin, xyz; mercator units a metre biases move, w
    /* 80 */ std::array<float, 4> flags; // metres travelled, lifted, clip-z bias, at the far plane
    /* 96 */
};
static_assert(sizeof(DeckDrawableUBO) == 6 * 16);

#if MLN_RENDER_BACKEND_VULKAN
#define deckEnumValue(packed, unpacked) unpacked
#else
#define deckEnumValue(packed, unpacked) packed
#endif

enum {
    idDeckPropsUBO = deckEnumValue(drawableReservedUBOCount, layerUBOStartId),
    deckLayerUBOCount
};

enum {
    idDeckDrawableUBO = deckEnumValue(deckLayerUBOCount, drawableUBOStartId),
    deckUBOCount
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
    deckVertexAttributeCount
};
static_assert(deckVertexAttributeCount <= maxAttributeCountPerShader);

} // namespace shaders
} // namespace mln
