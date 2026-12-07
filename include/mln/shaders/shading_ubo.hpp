#pragma once

#include <mln/shaders/layer_ubo.hpp>

#include <array>

namespace mln {
namespace shaders {

/// The map's shading for one frame, read alike by every receiver (terrain, shaded extrusions, the flat ground)
struct alignas(16) ShadingUBO {
    /*   0 */ std::array<float, 4> sun;              // strength (0: no sun map), a texel in uv, the depth a texel spans
    /*  16 */ std::array<float, 4> occlusion_ground; // occlusion strength and power, ground slope, ground shadow alpha
    /*  32 */ std::array<float, 4> shadow_color;     // rgb
    /*  48 */ std::array<float, 4> light;            // spill colour × lamplight strength, that strength
    /*  64 */ std::array<float, 4> shade;            // foot darkness, its band, roofline edge, edge width (device px)
    /*  80 */ std::array<float, 4> sun_tint;         // rgb, wall rise
    /*  96 */ std::array<float, 4> sky_tint;         // rgb, roof lift
    /* 112 */ std::array<float, 4> shade_flags;      // extrusions shaded, facades, lamplight height (metres)
    /* 128 */ std::array<float, 4> glass;            // rgb, glass mix
    /* 144 */ std::array<float, 4> window_light;     // rgb, window glow
    /* 160 */ std::array<float, 4> facade;           // night, lit share
    /* 176 */
};
static_assert(sizeof(ShadingUBO) == 11 * 16);

/// An extrusion tile drawn into a shading map: from the sun (depth), or from overhead (footprints, lit buildings)
struct alignas(16) ShadingCastDrawableUBO {
    /*   0 */ std::array<float, 4 * 4> matrix;
    /*  64 */ std::array<float, 4> dem_coords;
    /*  80 */ std::array<float, 4> dem_unpack;
    /*  96 */ float dem_dim;
    /* 100 */ float dem_exaggeration;
    /* 104 */ float dem_enabled;
    /* 108 */ float lit; // 1 draws what a lit building spills, 0 its footprint or depth
    /* 112 */ float base_t;
    /* 116 */ float height_t;
    /* 120 */ float facade_style_t;
    /* 124 */ float facade_seed_t;
    /* 128 */ float base;
    /* 132 */ float height;
    /* 136 */ float facade_style;
    /* 140 */ float facade_seed;
    /* 144 */
};
static_assert(sizeof(ShadingCastDrawableUBO) == 9 * 16);

/// One axis of the gaussian softening a map drawn from overhead
struct alignas(16) ShadingBlurUBO {
    /*  0 */ std::array<float, 2> step; // the step between taps in uv
    /*  8 */ std::array<float, 2> blur; // sigma in steps, mip level read
    /* 16 */
};
static_assert(sizeof(ShadingBlurUBO) == 16);

/// The flat ground the shading reaches, as one quad about the view
struct alignas(16) ShadingGroundDrawableUBO {
    /*   0 */ std::array<float, 4 * 4> matrix;
    /*  64 */ std::array<float, 4 * 4> sun_matrix;
    /* 128 */ std::array<float, 4 * 4> occlusion_matrix;
    /* 192 */
};
static_assert(sizeof(ShadingGroundDrawableUBO) == 12 * 16);

/// Soft discs of light: lamps' pools drawn into the lamplight from overhead, or their glows facing the camera
struct alignas(16) LightPoolUBO {
    /*   0 */ std::array<float, 4 * 4> matrix; // clip from the pools' frame
    /*  64 */ std::array<float, 12> local;     // the pools' centres into that frame, three padded columns
    /* 112 */ std::array<float, 4> params;     // radius scale; clip units per frame unit across and up for a glow, 0
    /* 128 */
};
static_assert(sizeof(LightPoolUBO) == 8 * 16);

} // namespace shaders
} // namespace mln
