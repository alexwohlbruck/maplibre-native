// Generated code, do not modify this file!
#pragma once
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::FillExtrusionShader, gfx::Backend::Type::OpenGL> {
    static constexpr const char* name = "FillExtrusionShader";
    static constexpr const char* vertex = R"(layout (location = 0) in vec2 a_pos;
layout (location = 1) in vec2 a_decimals_ed;
layout (location = 2) in vec2 a_normal2d;
// The lowest and highest ground under the polygon (fill_extrusion::anchorElevation)
layout (location = 3) in vec2 a_anchor_elevation;
out vec4 v_color;

layout (std140) uniform GlobalPaintParamsUBO {
    highp vec2 u_pattern_atlas_texsize;
    highp vec2 u_units_to_pixels;
    highp vec2 u_world_size;
    highp float u_camera_to_center_distance;
    highp float u_symbol_fade_change;
    highp float u_aspect_ratio;
    highp float u_pixel_ratio;
    highp float u_map_zoom;
    lowp float global_pad1;
};

layout (std140) uniform FillExtrusionDrawableUBO {
    highp mat4 u_matrix;
    highp vec2 u_pixel_coord_upper;
    highp vec2 u_pixel_coord_lower;
    highp float u_height_factor;
    highp float u_tile_ratio;
    // Interpolations
    highp float u_base_t;
    highp float u_height_t;
    highp float u_color_t;
    highp float u_pattern_from_t;
    highp float u_pattern_to_t;
    lowp float drawable_pad1;
    // 3D terrain elevation
    highp vec4 u_dem_coords;
    highp vec4 u_dem_unpack;
    highp float u_dem_dim;
    highp float u_dem_exaggeration;
    lowp float u_dem_enabled;
    lowp float drawable_pad2;
    // The shading: its interpolations, the sun's view and the ground's texture from the tile, and the z14 grid walls are measured on
    highp float u_roof_color_t;
    highp float u_facade_style_t;
    highp float u_facade_seed_t;
    lowp float drawable_pad3;
    highp mat4 u_sun_matrix;
    highp mat4 u_occlusion_matrix;
    highp vec2 u_wall_origin;
    highp float u_unit_metres;
    lowp float drawable_pad4;
};

uniform sampler2D u_dem;

layout (std140) uniform FillExtrusionTilePropsUBO {
    highp vec4 u_pattern_from;
    highp vec4 u_pattern_to;
    highp vec2 u_texsize;
    lowp float tileprops_pad1;
    lowp float tileprops_pad2;
};

layout (std140) uniform FillExtrusionPropsUBO {
    highp vec4 u_color;
    highp vec3 u_lightcolor;
    lowp float props_pad1;
    highp vec3 u_lightpos;
    highp float u_base;
    highp float u_height;
    highp float u_lightintensity;
    highp float u_vertical_gradient;
    highp float u_opacity;
    highp float u_fade;
    highp float u_from_scale;
    highp float u_to_scale;
    lowp float props_pad2;
    highp vec4 u_roof_color;
    highp float u_facade_style;
    highp float u_facade_seed;
    lowp float props_pad3;
    lowp float props_pad4;
};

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


out vec3 v_ambient;
out float v_facing;
out highp vec4 v_sun;
out float v_dark;
// Height up the wall (below 0 on a roof), the roofline edge's width in the same units, and how much of it shows
out vec3 v_edge;
// Metres along the wall, metres up it, and the roof's height (0 on a roof)
out highp vec3 v_wall;
out highp vec2 v_facade;
out highp vec2 v_light;

float shade_hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

#ifndef HAS_UNIFORM_u_base
layout (location = 4) in highp vec2 a_base;
#endif
#ifndef HAS_UNIFORM_u_height
layout (location = 5) in highp vec2 a_height;
#endif
#ifndef HAS_UNIFORM_u_color
layout (location = 6) in highp vec4 a_color;
#endif
#ifndef HAS_UNIFORM_u_roof_color
layout (location = 7) in highp vec4 a_roof_color;
#endif
#ifndef HAS_UNIFORM_u_facade_style
layout (location = 8) in highp vec2 a_facade_style;
#endif
#ifndef HAS_UNIFORM_u_facade_seed
layout (location = 9) in highp vec2 a_facade_seed;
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
    #ifndef HAS_UNIFORM_u_color
highp vec4 color = unpack_mix_color(a_color, u_color_t);
#else
highp vec4 color = u_color;
#endif
    #ifndef HAS_UNIFORM_u_roof_color
highp vec4 roof_color = unpack_mix_color(a_roof_color, u_roof_color_t);
#else
highp vec4 roof_color = u_roof_color;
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

    // A negative height hides the feature: every vertex lands outside clip space
    if (height < 0.0) {
        gl_Position = vec4(-2.0, -2.0, -2.0, 1.0);
        return;
    }

    vec3 normal = vec3(a_normal2d / 16384.0, a_normal2d.x == 0.0 && a_normal2d.y == 0.0 ? 1.0 : 0.0);

    // The shading measures the structure itself, before the terrain raises it
    float gradient_base = max(0.0, base);
    float gradient_height = max(0.0, height);

    // On the lowest ground under the polygon, ground-level floors in a 10 m basement, and a grounded roof clear of the
    // highest ground under it
    vec2 ground = a_anchor_elevation * u_dem_enabled;
    bool grounded = base <= 0.0;
    base = max(0.0, base) + ground.x - (grounded ? 10.0 : 0.0) * u_dem_enabled;
    height = max(0.0, height) + ground.x;
    if (grounded && u_dem_enabled > 0.0) height = max(height, ground.y + GROUND_CLEARANCE);

    float t = mod(a_decimals_ed.x, 2.0);
    float z = t > 0.0 ? height : base;
    vec2 decimals = unpack_float(floor(a_decimals_ed.x / 2.0)) / 128.0;
    vec2 pos = a_pos + decimals;

#ifdef PROJECTION_GLOBE
    // The shading is Mercator only; on the globe it stands aside (RenderShading). GL ES links a program only when the
    // vertex stage writes every input the fragment stage reads.
    gl_Position = projectTileFor3D(pos, z);
    v_ambient = vec3(0.0);
    v_facing = 0.0;
    v_sun = vec4(0.0);
    v_dark = 0.0;
    v_edge = vec3(0.0);
    v_wall = vec3(0.0);
    v_facade = vec2(0.0);
    v_light = vec2(0.0);
#else
    gl_Position = u_matrix * vec4(pos, z, 1);

    if (u_shade_flags.x > 0.0) {
        bool wall = normal.z == 0.0;
        float wall_ratio = wall ? t : -1.0;
        vec2 tangent = normalize(vec2(-normal.y, normal.x) + 1e-6);
        v_wall = vec3(dot(pos + u_wall_origin, tangent) * u_unit_metres, t > 0.0 ? gradient_height : gradient_base, wall ? gradient_height : 0.0);
        v_facade = vec2(facade_style, shade_hash(vec2(mod(facade_seed, 256.0), floor(facade_seed / 256.0)) + 0.5));

        // exp(-3) = 0.0498, 1 / (1 - exp(-3)) = 1.0524
        float band = u_shade.y;
        float dark = (wall_ratio < 0.0 || wall_ratio >= band) ? 0.0 : (exp(-3.0 * wall_ratio / band) - 0.0498) * 1.0524;
        v_dark = u_shade.x * dark;

        // The roofline edge is a width in pixels: the wall's top and foot differ from this vertex only in height,
        // which the matrix's third column carries
        vec4 top = gl_Position + (height - z) * u_matrix[2];
        vec4 foot = gl_Position + (base - z) * u_matrix[2];
        float wall_px = (top.w > 0.001 && foot.w > 0.001) ? length((top.xy / top.w - foot.xy / foot.w) * abs(u_units_to_pixels) * u_pixel_ratio) : 0.0;
        v_edge = vec3(wall_ratio, min(u_shade.w / max(wall_px, 1.0), 0.25), smoothstep(1.5, 4.0, wall_px / max(u_shade.w, 0.001)));

        vec4 surface = (!wall && roof_color.a > 0.0) ? roof_color : color;
        float luminance = dot(surface.rgb, vec3(0.2126, 0.7152, 0.0722));
        surface.rgb += vec3(0.03);
        float directional = clamp(dot(normal, u_lightpos), 0.0, 1.0);
        directional = mix(1.0 - u_lightintensity, max(1.0 - luminance + u_lightintensity, 1.0), directional);
        v_facing = dot(normal, normalize(u_lightpos));
        float rise = wall ? mix(1.0 - u_sun_tint.w, 1.0, sqrt(wall_ratio)) : 1.0 + u_sky_tint.w;
        v_color = vec4(clamp(surface.rgb * directional * mix(u_sky_tint.rgb, u_sun_tint.rgb, clamp(v_facing, 0.0, 1.0)) * rise, 0.0, 1.0), u_opacity);
        v_ambient = clamp(surface.rgb * (1.0 - u_lightintensity) * u_sky_tint.rgb * rise, 0.0, 1.0);
        v_sun = u_sun_matrix * vec4(pos, z, 1.0);
        v_light = (u_occlusion_matrix * vec4(pos, 0.0, 1.0)).xy;
        return;
    }
#endif

    // Relative luminance (how dark/bright is the surface color?)
    float colorvalue = color.r * 0.2126 + color.g * 0.7152 + color.b * 0.0722;

    v_color = vec4(0.0, 0.0, 0.0, 1.0);

    // Add slight ambient lighting so no extrusions are totally black
    vec4 ambientlight = vec4(0.03, 0.03, 0.03, 1.0);
    color += ambientlight;

    // Calculate cos(theta), where theta is the angle between surface normal and diffuse light ray
    float directional = clamp(dot(normal, u_lightpos), 0.0, 1.0);

    // Adjust directional so that
    // the range of values for highlight/shading is narrower
    // with lower light intensity
    // and with lighter/brighter surface colors
    directional = mix((1.0 - u_lightintensity), max((1.0 - colorvalue + u_lightintensity), 1.0), directional);

    // Add gradient along z axis of side surfaces
    if (normal.z == 0.0) {
        // This avoids another branching statement, but multiplies by a constant of 0.84 if no vertical gradient,
        // and otherwise calculates the gradient based on base + height
        float fMin = mix(0.7, 0.98, 1.0 - u_lightintensity);
        float factor = clamp((t + base) * pow(height / 150.0, 0.5), fMin, 1.0);
        directional *= (1.0 - u_vertical_gradient) + (u_vertical_gradient * factor);
    }

    // Assign final color based on surface + ambient light color, diffuse light directional, and light color
    // with lower bounds adjusted to hue of light
    // so that shading is tinted with the complementary (opposite) color to the light color
    v_color.r += clamp(color.r * directional * u_lightcolor.r, mix(0.0, 0.3, 1.0 - u_lightcolor.r), 1.0);
    v_color.g += clamp(color.g * directional * u_lightcolor.g, mix(0.0, 0.3, 1.0 - u_lightcolor.g), 1.0);
    v_color.b += clamp(color.b * directional * u_lightcolor.b, mix(0.0, 0.3, 1.0 - u_lightcolor.b), 1.0);
    v_color *= u_opacity;
}
)";
    static constexpr const char* fragment = R"(in vec4 v_color;
in vec3 v_ambient;
in float v_facing;
in highp vec4 v_sun;
in float v_dark;
in vec3 v_edge;
in highp vec3 v_wall;
in highp vec2 v_facade;
in highp vec2 v_light;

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


uniform highp sampler2DShadow u_sun_shadow;
uniform sampler2D u_occlusion;
// The lamplight from overhead, at the occlusion's coordinates: rgb what lamps throw, a what lit buildings spill
uniform sampler2D u_lights;

// 0 lit to 1 in the sun's shadow, for a point in the sun's clip space on a surface at `slope` to the light
float sun_shade(highp vec4 p, highp float slope) {
    if (u_sun.x <= 0.0) return 0.0;
    highp vec3 c = p.xyz / p.w * 0.5 + 0.5;
    highp vec2 edge = abs(c.xy * 2.0 - 1.0);
    highp float reach = max(edge.x, edge.y);
    if (reach >= 1.0 || c.z > 1.0) return 0.0;
    highp float z = c.z - (0.5 + 1.0 * min(slope, 4.0)) * u_sun.z;
    highp float d = 0.75 * u_sun.y;
    // Four filtered taps: a soft edge about three texels wide. Lod, as receivers sample inside a branch
    float lit = textureLod(u_sun_shadow, vec3(c.xy + vec2(-d, -d), z), 0.0) +
                textureLod(u_sun_shadow, vec3(c.xy + vec2(d, -d), z), 0.0) +
                textureLod(u_sun_shadow, vec3(c.xy + vec2(-d, d), z), 0.0) +
                textureLod(u_sun_shadow, vec3(c.xy + vec2(d, d), z), 0.0);
    return u_sun.x * (1.0 - lit * 0.25) * (1.0 - smoothstep(0.9, 1.0, reach));
}

// How much the buildings round a point on the ground close it in, 0 to the occlusion's strength
float ground_occlusion(highp vec2 uv) {
    if (u_occlusion_ground.x <= 0.0) return 0.0;
    highp vec2 edge = abs(uv * 2.0 - 1.0);
    highp float reach = max(edge.x, edge.y);
    if (reach >= 1.0) return 0.0;
    float near = clamp(2.0 * textureLod(u_occlusion, uv, 0.0).r, 0.0, 1.0);
    return u_occlusion_ground.x * pow(near, u_occlusion_ground.y) * (1.0 - smoothstep(0.8, 1.0, reach));
}

// The lamplight at a point of the ground: rgb from lamps, at its strength, and a the share lit buildings spill
vec4 lamp_light(highp vec2 uv) {
    if (u_light.a <= 0.0) return vec4(0.0);
    highp vec2 edge = abs(uv * 2.0 - 1.0);
    highp float reach = max(edge.x, edge.y);
    if (reach >= 1.0) return vec4(0.0);
    vec4 light = textureLod(u_lights, uv, 0.0) * (1.0 - smoothstep(0.8, 1.0, reach));
    return vec4(light.rgb * u_light.a, light.a);
}

// What the shading lays on the ground at a point, premultiplied: the shadow's tint over all it covers, and the
// lamplight added over them
vec4 ground_shade(highp vec4 sun, highp vec2 occlusion_uv) {
    float shadow = sun_shade(sun, u_occlusion_ground.z) * u_occlusion_ground.w;
    float occlusion = ground_occlusion(occlusion_uv);
    vec4 light = lamp_light(occlusion_uv);
    return vec4(u_shadow_color.rgb * shadow + light.rgb + u_light.rgb * light.a,
                1.0 - (1.0 - shadow) * (1.0 - occlusion));
}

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
    fragColor = v_color;

    if (u_shade_flags.x > 0.0) {
        float edge = v_edge.x < 0.0 ? 0.0 : v_edge.z * (1.0 - smoothstep(0.0, v_edge.y, 1.0 - v_edge.x));
        // A face in another's shadow takes the light of a face turned from the sun
        float facing = clamp(v_facing, 0.0, 1.0);
        float shade = facing > 0.0 ? sun_shade(v_sun, sqrt(1.0 - facing * facing) / max(facing, 0.2)) : 0.0;
        vec3 color = mix(v_color.rgb, v_ambient * 0.9, shade) * (1.0 - v_dark);
        if (u_shade_flags.y > 0.0 && v_wall.z > 0.0) color = shade_wall(color, v_wall, v_facade.y, v_facade.x);
        color *= 1.0 - u_shade.z * edge;
        // Lamplight reaches a wall near the ground, in the wall's own colour
        color += (color + 0.12) * lamp_light(v_light).rgb * exp(-max(v_wall.y, 0.0) / u_shade_flags.z);
        fragColor = vec4(color * v_color.a, v_color.a);
    }

#ifdef OVERDRAW_INSPECTOR
    fragColor = vec4(1.0);
#endif
}
)";
};

} // namespace shaders
} // namespace mln
