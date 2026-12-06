#pragma once

#include <mln/shaders/layer_ubo.hpp>
#include <mln/style/property_expression.hpp>
#include <mln/util/bitmask_operations.hpp>
#include <mln/gfx/gpu_expression.hpp>

namespace mln {
namespace shaders {

/// Which pass of an elevated line a drawable is (`LineElevationUBO::pass`)
enum class LineElevationPass : uint8_t {
    Unoccluded = 0, // whole, untested
    Underground = 1,
    Overground = 2,
};

/// The terrain under an elevated line's tile, and its pass. Zero for a line on the ground.
struct alignas(16) LineElevationUBO {
    /*  0 */ std::array<float, 4> dem_coords;
    /* 16 */ std::array<float, 4> dem_unpack;
    /* 32 */ float dem_dim;
    /* 36 */ float dem_exaggeration;
    /* 40 */ float dem_enabled;
    /* 44 */ float pass;
    /* 48 */
};
static_assert(sizeof(LineElevationUBO) == 3 * 16);

//
// Line

struct alignas(16) LineDrawableUBO {
    /*  0 */ std::array<float, 4 * 4> matrix;
    /* 64 */ float ratio;

    // Interpolations
    /* 68 */ float color_t;
    /* 72 */ float blur_t;
    /* 76 */ float opacity_t;
    /* 80 */ float gapwidth_t;
    /* 84 */ float offset_t;
    /* 88 */ float width_t;
    /* 92 */ float pad1; // Reused padding slot to flag terrain render-to-texture tiles
    /* 96 */ LineElevationUBO elevation;
    /* 144 */ float tile_fade_remaining; // share still hidden by the tile's fade-in (`parchment:tile-fade`)
    /* 148 */ float pad2;
    /* 152 */ float pad3;
    /* 156 */ float pad4;
    /* 160 */
};
static_assert(sizeof(LineDrawableUBO) == 10 * 16);

//
// Line gradient

struct alignas(16) LineGradientDrawableUBO {
    /*  0 */ std::array<float, 4 * 4> matrix;
    /* 64 */ float ratio;

    // Interpolations
    /* 68 */ float blur_t;
    /* 72 */ float opacity_t;
    /* 76 */ float gapwidth_t;
    /* 80 */ float offset_t;
    /* 84 */ float width_t;
    /* 88 */ float pad1;                // Reused padding slot to flag terrain render-to-texture tiles
    /* 92 */ float tile_fade_remaining; // share still hidden by the tile's fade-in (`parchment:tile-fade`)
    /* 96 */ LineElevationUBO elevation;
    /* 144 */
};
static_assert(sizeof(LineGradientDrawableUBO) == 9 * 16);

//
// Line pattern

struct alignas(16) LinePatternDrawableUBO {
    /*  0 */ std::array<float, 4 * 4> matrix;
    /* 64 */ float ratio;

    // Interpolations
    /* 68 */ float blur_t;
    /* 72 */ float opacity_t;
    /* 76 */ float gapwidth_t;
    /* 80 */ float offset_t;
    /* 84 */ float width_t;
    /* 88 */ float pattern_from_t;
    /* 92 */ float pattern_to_t;
    /* 96 */ float floorwidth_t;
    /* 100 */ float pad1;                // Reused padding slot to flag terrain render-to-texture tiles
    /* 104 */ float tile_fade_remaining; // share still hidden by the tile's fade-in (`parchment:tile-fade`)
    /* 108 */ float pad3;
    /* 112 */ LineElevationUBO elevation;
    /* 160 */
};
static_assert(sizeof(LinePatternDrawableUBO) == 10 * 16);

struct alignas(16) LinePatternTilePropsUBO {
    /*  0 */ std::array<float, 4> pattern_from;
    /* 16 */ std::array<float, 4> pattern_to;
    /* 32 */ std::array<float, 4> scale;
    /* 48 */ std::array<float, 2> texsize;
    /* 56 */ float fade;
    /* 60 */ float pad1;
    /* 64 */
};
static_assert(sizeof(LinePatternTilePropsUBO) == 4 * 16);

//
// Line SDF

struct alignas(16) LineSDFDrawableUBO {
    /*   0 */ std::array<float, 4 * 4> matrix;
    /*  64 */ std::array<float, 2> patternscale_a;
    /*  72 */ std::array<float, 2> patternscale_b;
    /*  80 */ float tex_y_a;
    /*  84 */ float tex_y_b;
    /*  88 */ float ratio;

    // Interpolations
    /*  92 */ float color_t;
    /*  96 */ float blur_t;
    /* 100 */ float opacity_t;
    /* 104 */ float gapwidth_t;
    /* 108 */ float offset_t;
    /* 112 */ float width_t;
    /* 116 */ float floorwidth_t;
    /* 120 */ float pad1;                // Reused padding slot to flag terrain render-to-texture tiles
    /* 124 */ float tile_fade_remaining; // share still hidden by the tile's fade-in (`parchment:tile-fade`)
    /* 128 */ LineElevationUBO elevation;
    /* 176 */
};
static_assert(sizeof(LineSDFDrawableUBO) == 11 * 16);

struct alignas(16) LineSDFTilePropsUBO {
    /*  0 */ float sdfgamma;
    /*  4 */ float mix;
    /*  8 */ float pad1;
    /* 12 */ float pad2;
    /* 16 */
};
static_assert(sizeof(LineSDFTilePropsUBO) == 16);

/// Expression properties that do not depend on the tile
enum class LineExpressionMask : uint32_t {
    None = 0,
    Color = 1 << 0,
    Opacity = 1 << 1,
    Blur = 1 << 2,
    Width = 1 << 3,
    GapWidth = 1 << 4,
    FloorWidth = 1 << 5,
    Offset = 1 << 6,
};

struct alignas(16) LineExpressionUBO {
    gfx::GPUExpression color;
    gfx::GPUExpression blur;
    gfx::GPUExpression opacity;
    gfx::GPUExpression gapwidth;
    gfx::GPUExpression offset;
    gfx::GPUExpression width;
    gfx::GPUExpression floorWidth;
};
static_assert(sizeof(LineExpressionUBO) % 16 == 0);

/// Evaluated properties that do not depend on the tile
struct alignas(16) LineEvaluatedPropsUBO {
    /*  0 */ Color color;
    /* 16 */ float blur;
    /* 20 */ float opacity;
    /* 24 */ float gapwidth;
    /* 28 */ float offset;
    /* 32 */ float width;
    /* 36 */ float floorwidth;
    /* 40 */ LineExpressionMask expressionMask;
    /* 44 */ float viewport_aligned; // `line-pitch-alignment: viewport`, read by elevated lines
    /* 48 */ float horizon_fade;     // 1 to fade toward the horizon (`parchment:horizon-fade`)
    /* 52 */ float pad1;
    /* 56 */ float pad2;
    /* 60 */ float pad3;
    /* 64 */
};
static_assert(sizeof(LineEvaluatedPropsUBO) == 4 * 16);

#if MLN_UBO_CONSOLIDATION

union LineDrawableUnionUBO {
    LineDrawableUBO lineDrawableUBO;
    LineGradientDrawableUBO lineGradientDrawableUBO;
    LinePatternDrawableUBO linePatternDrawableUBO;
    LineSDFDrawableUBO lineSDFDrawableUBO;
};

union LineTilePropsUnionUBO {
    LinePatternTilePropsUBO linePatternTilePropsUBO;
    LineSDFTilePropsUBO lineSDFTilePropsUBO;
};

#endif

} // namespace shaders
} // namespace mln
