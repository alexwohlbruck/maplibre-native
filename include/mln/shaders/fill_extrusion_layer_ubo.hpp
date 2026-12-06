#pragma once

#include <mln/shaders/layer_ubo.hpp>

#include <array>

namespace mln {
namespace shaders {

struct alignas(16) FillExtrusionDrawableUBO {
    /*   0 */ std::array<float, 4 * 4> matrix;
    /*  64 */ std::array<float, 2> pixel_coord_upper;
    /*  72 */ std::array<float, 2> pixel_coord_lower;
    /*  80 */ float height_factor;
    /*  84 */ float tile_ratio;

    // Interpolations
    /*  88 */ float base_t;
    /*  92 */ float height_t;
    /*  96 */ float color_t;
    /* 100 */ float pattern_from_t;
    /* 104 */ float pattern_to_t;
    /* 108 */ float pad1;

    // 3D terrain elevation; see RenderTerrain::getTerrainData
    /* 112 */ std::array<float, 4> dem_coords; // scale, x offset, y offset into the DEM tile, unused
    /* 128 */ std::array<float, 4> dem_unpack; // DEM unpack vector for the source's encoding
    /* 144 */ float dem_dim;
    /* 148 */ float dem_exaggeration;
    /* 152 */ float dem_enabled;
    /* 156 */ float pad2;

    // The shading (RenderShading): interpolations, the sun's view and the ground's texture from the tile, and the
    // z14 grid the walls are measured on
    /* 160 */ float roof_color_t;
    /* 164 */ float facade_style_t;
    /* 168 */ float facade_seed_t;
    /* 172 */ float pad3;
    /* 176 */ std::array<float, 4 * 4> sun_matrix;
    /* 240 */ std::array<float, 4 * 4> occlusion_matrix;
    /* 304 */ std::array<float, 2> wall_origin;
    /* 312 */ float unit_metres;
    /* 316 */ float pad4;
    /* 320 */
};
static_assert(sizeof(FillExtrusionDrawableUBO) == 20 * 16);

struct alignas(16) FillExtrusionTilePropsUBO {
    /*  0 */ std::array<float, 4> pattern_from;
    /* 16 */ std::array<float, 4> pattern_to;
    /* 32 */ std::array<float, 2> texsize;
    /* 40 */ float pad1;
    /* 44 */ float pad2;
    /* 48 */
};
static_assert(sizeof(FillExtrusionTilePropsUBO) == 3 * 16);

/// Evaluated properties that do not depend on the tile
struct alignas(16) FillExtrusionPropsUBO {
    /*  0 */ Color color;
    /* 16 */ std::array<float, 3> light_color;
    /* 28 */ float pad1;
    /* 32 */ std::array<float, 3> light_position;
    /* 44 */ float base;
    /* 48 */ float height;
    /* 52 */ float light_intensity;
    /* 56 */ float vertical_gradient;
    /* 60 */ float opacity;
    /* 64 */ float fade;
    /* 68 */ float from_scale;
    /* 72 */ float to_scale;
    /* 76 */ float pad2;
    /* 80 */ Color roof_color;
    /* 96 */ float facade_style;
    /* 100 */ float facade_seed;
    /* 104 */ float pad3;
    /* 108 */ float pad4;
    /* 112 */
};
static_assert(sizeof(FillExtrusionPropsUBO) == 7 * 16);

} // namespace shaders
} // namespace mln
