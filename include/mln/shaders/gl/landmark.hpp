// Generated code, do not modify this file!
#pragma once
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::LandmarkShader, gfx::Backend::Type::OpenGL> {
    static constexpr const char* name = "LandmarkShader";
    static constexpr const char* vertex = R"(layout (std140) uniform LandmarkPropsUBO {
    highp vec4 u_style_light;
    highp vec4 u_flavor;
    highp vec4 u_foliage_alt;
};

// The landmark layer's blocks (landmark_layer_ubo.hpp), shared by the draw and cast programs
layout (std140) uniform LandmarkDrawableUBO {
    highp mat4 u_matrix;
    highp mat4 u_sun_matrix;
    highp mat4 u_light_uv;
    highp mat4 u_node;
    highp vec4 u_local[3];
    highp vec4 u_turn[3];
    highp vec4 u_bounds;
    highp vec4 u_eye;
    highp vec4 u_ground[13];
    highp vec4 u_place;
    highp vec4 u_look;
    highp vec4 u_palette;
    highp vec4 u_draw;
    highp vec4 u_colors[16];
    highp vec4 u_emissions[16];
};

// The landmark vertex transform (the web's DRAW_VS): model space through the moving node, the axis swap, bearing and
// scale into the anchor's metres (east, south, up), and the ground under the model on its 7 x 7 grid.
layout (location = 0) in vec3 a_position;
layout (location = 1) in vec3 a_normal;
layout (location = 2) in vec2 a_uv;
layout (location = 3) in float a_material;
layout (location = 4) in float a_floodlight;

mat3 landmark_local() {
    return mat3(u_local[0].xyz, u_local[1].xyz, u_local[2].xyz);
}

mat3 landmark_turn() {
    return mat3(u_turn[0].xyz, u_turn[1].xyz, u_turn[2].xyz);
}

highp float landmark_ground_at(int i, int j) {
    int k = j * 7 + i;
    return u_ground[k / 4][k - (k / 4) * 4];
}

// The ground at a plan point, held at the grid's edge beyond it
highp float landmark_ground_under(highp vec2 xz) {
    highp vec2 span = max(u_bounds.zw - u_bounds.xy, vec2(1e-3));
    highp vec2 g = clamp((xz - u_bounds.xy) / span, 0.0, 1.0) * 6.0;
    ivec2 c = min(ivec2(floor(g)), ivec2(5));
    highp vec2 f = g - vec2(c);
    return mix(mix(landmark_ground_at(c.x, c.y), landmark_ground_at(c.x + 1, c.y), f.x),
               mix(landmark_ground_at(c.x, c.y + 1), landmark_ground_at(c.x + 1, c.y + 1), f.x),
               f.y);
}


out highp vec3 v_normal;
out highp vec2 v_uv;
out highp float v_floor;
out highp vec3 v_model;
out highp vec3 v_model_normal;
out highp vec4 v_sun;
out highp vec2 v_light_uv;
out highp vec3 v_anchor;
flat out highp vec3 v_color;
flat out highp vec3 v_emission;
flat out highp float v_role;
out highp float v_floodlight;
out highp float v_above;

void main() {
    int m = int(a_material);
    v_floodlight = a_floodlight;
    v_color = u_colors[m].rgb;
    v_emission = u_emissions[m].rgb;
    v_role = u_emissions[m].a;
    mat3 node = mat3(u_node);
    v_normal = landmark_turn() * (node * a_normal);
    v_uv = a_uv;
    highp vec3 p = (u_node * vec4(a_position, 1.0)).xyz;
    highp vec3 q = landmark_local() * p;
    v_floor = q.z - u_place.y;
    v_above = (p.y - landmark_ground_under(p.xz) - u_place.x) * u_place.z;
    v_model = vec3(p.x, p.z, p.y) * u_place.z;
    v_model_normal = node * a_normal;
    v_sun = u_sun_matrix * vec4(q, 1.0);
    v_light_uv = (u_light_uv * vec4(q, 1.0)).xy;
    v_anchor = q;
    gl_Position = u_matrix * vec4(q, 1.0);
    // A lamp is drawn lit, at night, or not at all
    if (v_role == 2.0 && u_flavor.w < 0.5) gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
}
)";
    static constexpr const char* fragment = R"(layout (std140) uniform LandmarkPropsUBO {
    highp vec4 u_style_light;
    highp vec4 u_flavor;
    highp vec4 u_foliage_alt;
};

// The landmark layer's blocks (landmark_layer_ubo.hpp), shared by the draw and cast programs
layout (std140) uniform LandmarkDrawableUBO {
    highp mat4 u_matrix;
    highp mat4 u_sun_matrix;
    highp mat4 u_light_uv;
    highp mat4 u_node;
    highp vec4 u_local[3];
    highp vec4 u_turn[3];
    highp vec4 u_bounds;
    highp vec4 u_eye;
    highp vec4 u_ground[13];
    highp vec4 u_place;
    highp vec4 u_look;
    highp vec4 u_palette;
    highp vec4 u_draw;
    highp vec4 u_colors[16];
    highp vec4 u_emissions[16];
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


uniform sampler2D u_mask;

in highp vec3 v_normal;
in highp vec2 v_uv;
in highp float v_floor;
in highp vec3 v_model;
in highp vec3 v_model_normal;
in highp vec4 v_sun;
in highp vec2 v_light_uv;
in highp vec3 v_anchor;
flat in highp vec3 v_color;
flat in highp vec3 v_emission;
flat in highp float v_role;
in highp float v_floodlight;
in highp float v_above;

const highp vec3 LUMA = vec3(0.2126, 0.7152, 0.0722);

// The mask, its alpha scaled up with the mip level sampled so a thin lattice keeps its coverage far off
void landmark_cut() {
    if (u_draw.y < 0.0) return;
    highp float a = texture(u_mask, v_uv).a;
    highp vec2 texels = v_uv * vec2(textureSize(u_mask, 0));
    highp vec2 d = max(abs(dFdx(texels)), abs(dFdy(texels)));
    a *= 1.0 + max(0.0, log2(max(d.x, d.y))) * 0.3;
    if (a < u_draw.y) discard;
}

highp float hash3(highp vec3 p) {
    p = fract(p * 0.3183099 + 0.1);
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

highp float landmark_noise3(highp vec3 x) {
    highp vec3 i = floor(x), f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(hash3(i), hash3(i + vec3(1, 0, 0)), f.x), mix(hash3(i + vec3(0, 1, 0)), hash3(i + vec3(1, 1, 0)), f.x), f.y),
               mix(mix(hash3(i + vec3(0, 0, 1)), hash3(i + vec3(1, 0, 1)), f.x), mix(hash3(i + vec3(0, 1, 1)), hash3(i + vec3(1, 1, 1)), f.x), f.y),
               f.z);
}

bool is_surface(highp float role) { return role >= 6.0 && role <= 10.0; }
bool is_flat_surface(highp float role) { return role >= 8.0 && role <= 10.0; }

highp vec3 surface_color(highp vec3 base, highp float role, highp vec3 at) {
    if (role == 6.0) {
        highp float patches = landmark_noise3(at * 0.35);
        base = mix(base, u_foliage_alt.rgb, smoothstep(0.25, 0.75, patches));
        return base * mix(0.88, 1.08, landmark_noise3(at * 1.05 + 7.0));
    }
    if (role == 8.0) return base * mix(0.95, 1.04, landmark_noise3(at * 0.20));
    return base;
}

// The lamplight on the ground under a point, fading with its height over the ground
highp vec3 landmark_lamp_light(highp vec2 uv, highp float height) {
    if (u_light.a <= 0.0) return vec3(0.0);
    highp vec2 edge = abs(uv * 2.0 - 1.0);
    highp float reach = max(edge.x, edge.y);
    if (reach >= 1.0) return vec3(0.0);
    highp vec4 light = textureLod(u_lights, uv, 0.0);
    return (light.rgb * u_light.a + u_light.rgb * light.a) * (1.0 - smoothstep(0.8, 1.0, reach)) *
           exp(-max(height, 0.0) / max(u_shade_flags.z, 1e-3));
}

void main() {
    if (v_floor < 0.0) discard;
    landmark_cut();
    highp float cover = 0.35 / max(length(fwidth(v_model)), 1e-4);
    highp float alpha = v_role == 3.0 ? min(cover, 1.0)
        : v_role == 4.0 ? min(cover, 1.0) * smoothstep(0.90, 1.60, cover)
        : 1.0;
    if (alpha < 0.02) discard;
    highp vec4 paint = u_palette.w > 0.5 ? texture(u_mask, v_uv) : vec4(1.0);
    highp vec3 base = v_color * paint.rgb;
    highp vec3 own = base;
    highp float opacity_in = u_draw.z;
    bool glass = opacity_in < 1.0;
    bool neon = v_role == 5.0;
    bool surface = is_surface(v_role);
    highp float harmony_in = u_look.y;
    highp vec3 pulled = u_palette.rgb * mix(u_flavor.x, 0.95, dot(base, LUMA));
    highp vec3 toned = min(base * dot(pulled, LUMA) / max(dot(base, LUMA), 0.02), 1.0);
    base = glass || neon ? base : surface ? surface_color(base, v_role, v_model) : mix(base + (1.0 - base) * u_look.z, toned, u_look.w);
    highp float hi = max(base.r, max(base.g, base.b));
    highp float chroma = (hi - min(base.r, min(base.g, base.b))) / max(hi, 0.02);
    highp float harmony = mix(max(harmony_in, u_flavor.y), harmony_in, smoothstep(0.08, 0.35, chroma));
    base = mix(base, pulled, neon || surface ? 0.0 : glass ? harmony_in * 0.3 : harmony);
    highp vec3 n = normalize(v_normal);
    if (!gl_FrontFacing) n = -n;
    highp float value = dot(base, LUMA);
    highp float facing = clamp(dot(n, normalize(u_style_light.xyz)), 0.0, 1.0);
    highp float in_shadow = facing > 0.0 ? sun_shade(v_sun, sqrt(1.0 - facing * facing) / max(facing, 0.2)) : 0.0;
    highp float directional = clamp(dot(n, u_style_light.xyz), 0.0, 1.0) * (1.0 - in_shadow);
    directional = mix(1.0 - u_style_light.w, max(1.0 - value + u_style_light.w, 1.0), directional);
    if (glass) directional = mix(directional, 1.0, 0.7);
    highp float sky = mix(0.84, 1.05, n.z * 0.5 + 0.5);
    highp vec3 shaded = clamp((base + 0.03) * directional * sky * (1.0 - 0.1 * in_shadow), 0.0, 1.0);
    highp float height = u_eye.w;
    highp float rise = max(v_above, 0.0) / max(height, 1.0);
    highp float band_share = max(u_shade.y, 0.01);
    highp float band = rise < band_share ? (exp(-3.0 * rise / band_share) - 0.0498) * 1.0524 : 0.0;
    shaded *= 1.0 - u_shade.x * band * (1.0 - smoothstep(0.7, 0.95, n.z));
    if (is_flat_surface(v_role)) shaded = mix(shaded, base * (1.0 - 0.25 * in_shadow), smoothstep(0.80, 0.97, n.z));
    if (v_role == 1.0) {
        highp vec3 mn = abs(v_model_normal);
        bool wall = mn.y < 0.6;
        highp vec3 f = height < 8.0
            ? vec3(1.0, 0.5, u_look.x)
            : facade(mn.x > mn.z ? v_model.y : v_model.x, v_model.z, height, u_look.x, height > 36.0 ? 1.0 : 2.0, 2.5);
        f.x = u_draw.x > 0.5 ? 1.0 - paint.a : (wall ? f.x : 1.0);
        if (!wall) f.y = 0.0;
        shaded = facade_shade(shaded, f);
    }
    shaded += (base + 0.06) * landmark_lamp_light(v_light_uv, v_above);
    highp float night = u_flavor.w;
    highp float crown_share = u_place.w;
    highp float crown = night * smoothstep(height * (1.0 - crown_share), height, v_model.z) * step(0.001, crown_share);
    highp float flood = mix(1.0, 0.50, smoothstep(0.2, 0.9, n.z)) * (1.0 - 0.35 * (0.5 - 0.5 * dot(n.xy, vec2(0.6, -0.8))));
    shaded = mix(shaded, u_window_light.rgb * 0.9 * flood, crown * 0.45);
    highp vec3 floodlit = min(v_color * paint.rgb * vec3(0.949, 0.851, 0.722) * flood, 1.0);
    shaded = mix(shaded, floodlit, clamp(v_floodlight, 0.0, 1.0) * night * 0.75);
    if (v_emission != vec3(0.0)) {
        highp vec3 lit = pow(shaded, vec3(2.2)) + v_emission;
        shaded = pow(clamp(lit, 0.0, 1.0), vec3(1.0 / 2.2));
    }
    if (v_role == 2.0) shaded = pow(min(v_emission, 1.0), vec3(1.0 / 2.2));
    if (neon) {
        highp vec3 glow = pow(min(pow(own, vec3(2.2)) * 1.30 + 0.04, 1.0), vec3(1.0 / 2.2));
        glow *= mix(0.70, 1.0, abs(dot(n, normalize(u_eye.xyz - v_anchor))));
        shaded = mix(shaded, glow, night);
    }
    highp float opacity = opacity_in;
    if (glass) {
        highp float facing_eye = abs(dot(n, normalize(u_eye.xyz - v_anchor)));
        opacity = mix(opacity_in, 1.0, 0.85 * pow(1.0 - facing_eye, 3.0));
    }
    highp float a = alpha * opacity * u_flavor.z;
    fragColor = vec4(shaded * a, a);
}
)";
};

} // namespace shaders
} // namespace mln
