// Generated code, do not modify this file!
#pragma once
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::ShadingCastShader, gfx::Backend::Type::OpenGL> {
    static constexpr const char* name = "ShadingCastShader";
    static constexpr const char* vertex = R"(// An extrusion as the map's shading sees it, from the sun or from overhead: where it stands, and nothing else
layout (location = 0) in vec2 a_pos;
layout (location = 1) in vec2 a_decimals_ed;
// The lowest and highest ground under the polygon (fill_extrusion::anchorElevation)
layout (location = 2) in vec2 a_anchor_elevation;

layout (std140) uniform ShadingCastDrawableUBO {
    highp mat4 u_matrix;
    highp vec4 u_dem_coords;
    highp vec4 u_dem_unpack;
    highp float u_dem_dim;
    highp float u_dem_exaggeration;
    highp float u_dem_enabled;
    highp float u_lit;
    highp float u_base_t;
    highp float u_height_t;
    highp float u_facade_style_t;
    highp float u_facade_seed_t;
    highp float u_base;
    highp float u_height;
    highp float u_facade_style;
    highp float u_facade_seed;
};

uniform sampler2D u_dem;

// The building's style, its seed as the shaded walls hash it, and its height
out highp vec3 v_lit;

float shade_hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

#ifndef HAS_UNIFORM_u_base
layout (location = 3) in highp vec2 a_base;
#endif
#ifndef HAS_UNIFORM_u_height
layout (location = 4) in highp vec2 a_height;
#endif
#ifndef HAS_UNIFORM_u_facade_style
layout (location = 5) in highp vec2 a_facade_style;
#endif
#ifndef HAS_UNIFORM_u_facade_seed
layout (location = 6) in highp vec2 a_facade_seed;
#endif

void main() {
    #ifndef HAS_UNIFORM_u_base
highp float base = unpack_mix_vec2(a_base, u_base_t);
#else
highp float base = u_base;
#endif
    #ifndef HAS_UNIFORM_u_height
highp float height = unpack_mix_vec2(a_height, u_height_t);
#else
highp float height = u_height;
#endif
    #ifndef HAS_UNIFORM_u_facade_style
highp float facade_style = unpack_mix_vec2(a_facade_style, u_facade_style_t);
#else
highp float facade_style = u_facade_style;
#endif
    #ifndef HAS_UNIFORM_u_facade_seed
highp float facade_seed = unpack_mix_vec2(a_facade_seed, u_facade_seed_t);
#else
highp float facade_seed = u_facade_seed;
#endif

    v_lit = vec3(facade_style, shade_hash(vec2(mod(facade_seed, 256.0), floor(facade_seed / 256.0)) + 0.5), max(0.0, height));
    if (height < 0.0) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        return;
    }

    // Where the extrusion stands (fill_extrusion.vertex.glsl), without its basement
    vec2 ground = a_anchor_elevation * u_dem_enabled;
    bool grounded = base <= 0.0;
    base = max(0.0, base) + ground.x;
    height = max(0.0, height) + ground.x;
    if (grounded && u_dem_enabled > 0.0) height = max(height, ground.y + GROUND_CLEARANCE);

    float top = mod(a_decimals_ed.x, 2.0);
    vec2 decimals = unpack_float(floor(a_decimals_ed.x / 2.0)) / 128.0;
    gl_Position = u_matrix * vec4(a_pos + decimals, top > 0.0 ? height : base, 1.0);
}
)";
    static constexpr const char* fragment = R"(layout (std140) uniform ShadingCastDrawableUBO {
    highp mat4 u_matrix;
    highp vec4 u_dem_coords;
    highp vec4 u_dem_unpack;
    highp float u_dem_dim;
    highp float u_dem_exaggeration;
    highp float u_dem_enabled;
    highp float u_lit;
    highp float u_base_t;
    highp float u_height_t;
    highp float u_facade_style_t;
    highp float u_facade_seed_t;
    highp float u_base;
    highp float u_height;
    highp float u_facade_style;
    highp float u_facade_seed;
};

in highp vec3 v_lit;

// The map's shading (RenderShading), read alike by every receiver
layout (std140) uniform ShadingUBO {
    highp vec4 u_sun; // strength (0 with no sun map), a texel in uv, the depth a texel spans, unused
    highp vec4 u_occlusion_ground; // occlusion strength (0 with none) and power, ground slope to the light, ground shadow darkness
    highp vec4 u_shadow_color; // rgb, unused
    highp vec4 u_light; // the spill's colour at the lamplight's strength, and that strength (0 by day)
    highp vec4 u_shade; // wall foot darkness, its share of the wall, roofline edge darkness, its width in device px
    highp vec4 u_sun_tint; // rgb, how much lighter a wall's top is than its foot
    highp vec4 u_sky_tint; // rgb, how much lighter a roof is than the walls
    highp vec4 u_shade_flags; // extrusions shaded (1 or 0), facades (1 or 0), metres up a wall lamplight fades over, unused
    highp vec4 u_glass; // facade glass rgb, how much of it is the glass's own colour
    highp vec4 u_window_light; // rgb, window glow
    highp vec4 u_facade; // night (1 lights windows), share of lit buildings, unused, unused
};

// The built-in facades (the web app's facade-shader.ts): soft glass bands, a look per kind of building, and at night a
// share of the buildings lit in long stretches. Generated per fragment and box-filtered. Uses ShadingUBO.
precision highp float;

// Styles: 0 plain, 1 curtain, 2 punched, 3 shopfront, 4 industrial, 5 parking, 6 house; 15 unknown, guessed

float facade_hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

// Integral of a pulse train with one window of width d centred in each unit cell
float facade_pulse_int(float x, float d) {
    return floor(x) * d + clamp(fract(x) - 0.5 * (1.0 - d), 0.0, d);
}

// Share of [x - w/2, x + w/2] covered by windows: exact box filter of the train
float facade_pulse(float x, float d, float w) {
    w = max(w, 1e-4);
    return (facade_pulse_int(x + 0.5 * w, d) - facade_pulse_int(x - 0.5 * w, d)) / w;
}

// 1 inside [lo, hi] in units of y, softened over the pixel footprint wy
float facade_between(float y, float lo, float hi, float wy) {
    return clamp((y - lo) / max(wy, 1e-4) + 0.5, 0.0, 1.0) * clamp((hi - y) / max(wy, 1e-4) + 0.5, 0.0, 1.0);
}

// How much of a style's buildings keep lights on, as a share of the share asked for
float facade_lit_share(int s) {
    if (s == 1) return 0.3;
    if (s == 2) return 0.35;
    if (s == 3) return 0.6;
    if (s == 4 || s == 5) return 0.0;
    return 0.3;
}

// 1 for a building whose lights are on tonight
float facade_on(float seed, int s, float lit_share) {
    return step(facade_hash(vec2(seed * 61.0, 3.7)), lit_share * facade_lit_share(s) * u_facade.y);
}

// A style for a building whose kind is not known, from its height and seed
float facade_guess(float height, float seed) {
    float r = fract(seed * 13.7);
    if (height < 9.0) return r < 0.6 ? 6.0 : 0.0;
    if (height < 16.0) return r < 0.5 ? 3.0 : r < 0.85 ? 2.0 : 0.0;
    if (height < 45.0) return r < 0.6 ? 2.0 : r < 0.9 ? 1.0 : 0.0;
    return r < 0.7 ? 1.0 : 2.0;
}

// Glass coverage, the share of it lit, and 0 warm to 1 cool light, at metres along and up a wall of a roof height
vec3 facade(float along, float up, float height, float seed, float style, float lit_share) {
    int s = int(style + 0.5);
    if (s == 0 || height < 3.0) return vec3(0.0);
    float storey_m = s == 6 ? 3.0 : 3.8;
    float levels = max(1.0, floor(height / storey_m + 0.35));
    float storey = height / levels;
    float y = up / storey;
    float wy = fwidth(y);
    // Under about two pixels a storey: flat average, nothing to shimmer
    float far = smoothstep(0.35, 0.6, wy);
    float s1 = fract(seed * 7.13), s2 = fract(seed * 3.71);

    float bay = 3.2, dx = 0.5, dy = 0.45, lo = 0.0, hi = levels - 0.3, stretch = 4.0, share = 0.22, cool = 0.0;
    if (s == 1) { bay = 1.6; dx = 0.9; dy = 0.52; stretch = 12.0; share = 0.25; cool = 1.0; }
    else if (s == 3) { hi = height > 14.0 ? hi : 1.0; share = 0.9; stretch = 30.0; }
    else if (s == 4) { dy = 0.22; dx = 0.8; bay = 4.0; lo = levels - 1.0; }
    else if (s == 5) { dy = 0.4; dx = 0.92; bay = 6.0; }
    else if (s != 2) { bay = 4.0; dx = 0.3; dy = 0.38; stretch = 1.0; share = 0.5; }
    float row_y = y - 0.15;
    float rows = mix(facade_pulse(row_y, dy, wy), dy, far);
    // A shopfront is one tall pane across the ground storey
    if (s == 3 && y < 1.0) rows = facade_between(y, 0.1, 0.85, wy);
    float x = along / bay;
    float wx = fwidth(x);
    // Columns only once a bay is six pixels wide; until then each floor is one band
    float cols = mix(dx, facade_pulse(x, dx, wx), smoothstep(0.25, 0.15, wx));
    float glass = rows * cols * facade_between(y, lo, hi, wy);

    // Most buildings stay dark; a lit one has a few floors lit in long stretches
    float on = facade_on(seed, s, lit_share);
    vec2 cell = vec2(floor(x / stretch + s2 * 5.0), floor(row_y));
    float lit = on * step(facade_hash(cell + seed * 97.0), share * mix(0.6, 1.4, s1));
    lit = mix(lit, on * share, far);
    return vec3(glass, lit, cool);
}

// Glass a soft cool tint of its wall by day; at night unlit glass barely darker and lit glass a gentle glow
vec3 facade_shade(vec3 wall, vec3 f) {
    vec3 glass = mix(wall, u_glass.rgb * (0.55 + 0.6 * dot(wall, vec3(0.2126, 0.7152, 0.0722))), u_glass.a);
    vec3 light = mix(u_window_light.rgb, vec3(0.8, 0.8, 0.76), f.z * 0.5);
    vec3 lit = mix(glass, light, f.y * u_facade.x * u_window_light.a);
    return mix(wall, lit, f.x);
}

// A shaded wall's colour with its facade: `wall` is metres along it, metres up it and the roof's height
vec3 shade_wall(vec3 color, vec3 wall, float seed, float style) {
    if (style > 14.5) style = facade_guess(wall.z, seed);
    return facade_shade(color, facade(wall.x, wall.y, wall.z, seed, style, 1.0));
}

// How much light a building spills on the ground round it, 0 to 1
float wall_light(float seed, float style, float height) {
    if (style > 14.5) style = facade_guess(height, seed);
    int s = int(style + 0.5);
    if (s == 0 || height < 3.0) return 0.0;
    return u_facade.x * facade_on(seed, s, 1.0) * (s == 3 ? 1.0 : 0.6);
}

precision mediump float;


void main() {
    // What a lit building spills on the ground, into the lamplight's alpha; otherwise its footprint
    fragColor = u_lit > 0.0 ? vec4(0.0, 0.0, 0.0, clamp(wall_light(v_lit.y, v_lit.x, v_lit.z), 0.0, 1.0)) : vec4(1.0);
}
)";
};

} // namespace shaders
} // namespace mln
