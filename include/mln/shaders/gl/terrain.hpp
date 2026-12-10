// Generated code, do not modify this file!
#pragma once
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::TerrainShader, gfx::Backend::Type::OpenGL> {
    static constexpr const char* name = "TerrainShader";
    static constexpr const char* vertex = R"(out vec2 v_uv;
out float v_elevation;
out highp float v_depth;
out highp float v_horizon_distance;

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

layout (std140) uniform TerrainDrawableUBO {
    highp mat4 u_matrix;
    highp vec4 u_dem_tile_coords;
    highp float u_skirt_edges; // edges with a neighbor tile: north 1, east 2, south 4, west 8
    highp float u_relief_unit_metres;
    highp float u_relief_intensity;
    lowp float drawable_pad1;
    highp vec4 u_relief; // the light's unit direction in tile space, and the relief's strength
    highp mat4 u_sun_matrix; // the shading's sun view, and its ground texture, from the tile
    highp mat4 u_occlusion_matrix;
};

layout (std140) uniform TerrainEvaluatedPropsUBO {
    highp vec4 u_unpack;
    highp float u_exaggeration;
    highp float u_elevation_offset;
    lowp float props_pad1;
    lowp float props_pad2;
    highp vec4 u_haze_color; // premultiplied; clear when there is no haze
    highp vec2 u_haze_ramp; // haze = clamp(x - y / view depth, 0, 1)^2
    lowp float props_pad3;
    lowp float props_pad4;
    highp vec4 u_horizon_haze_color; // premultiplied; the ground hazes into it toward the horizon
};

layout (location = 0) in vec4 a_pos; // xy = tile position, z = skirt flag (1 = skirt vertex)

uniform sampler2D u_dem;

out float v_relief;
out highp vec4 v_sun;
out highp vec2 v_occlusion;

// Exact C1-continuous 2-texel central-difference relief normal reusing the 4 elevation texels
// (8 extra VTFs, 12 total — no texel-edge saw-tooth discontinuity at any zoom).
float relief_shade(ivec2 c, vec2 f, ivec2 hi, float tl, float tr, float bl, float br) {
    float a0 = mix(dem_texel(u_dem, clamp(c + ivec2(-1, 0), ivec2(0), hi), u_unpack),
                   dem_texel(u_dem, clamp(c + ivec2(-1, 1), ivec2(0), hi), u_unpack), f.y);
    float a1 = mix(tl, bl, f.y);
    float a2 = mix(tr, br, f.y);
    float a3 = mix(dem_texel(u_dem, clamp(c + ivec2(2, 0), ivec2(0), hi), u_unpack),
                   dem_texel(u_dem, clamp(c + ivec2(2, 1), ivec2(0), hi), u_unpack), f.y);
    highp float dx = (mix(a2, a3, f.x) - mix(a0, a1, f.x)) * u_exaggeration;

    float b0 = mix(dem_texel(u_dem, clamp(c + ivec2(0, -1), ivec2(0), hi), u_unpack),
                   dem_texel(u_dem, clamp(c + ivec2(1, -1), ivec2(0), hi), u_unpack), f.x);
    float b1 = mix(tl, tr, f.x);
    float b2 = mix(bl, br, f.x);
    float b3 = mix(dem_texel(u_dem, clamp(c + ivec2(0, 2), ivec2(0), hi), u_unpack),
                   dem_texel(u_dem, clamp(c + ivec2(1, 2), ivec2(0), hi), u_unpack), f.x);
    highp float dy = (mix(b2, b3, f.y) - mix(b0, b1, f.y)) * u_exaggeration;

    highp float span_units = 2.0 / max(u_dem_tile_coords.x * u_dem_tile_coords.w, 1e-6);
    highp vec3 n = normalize(vec3(-dx, -dy, span_units * u_relief_unit_metres));
    float floor_light = 1.0 - u_relief_intensity;
    float slope = mix(floor_light, 1.0, clamp(dot(n, u_relief.xyz), 0.0, 1.0));
    float level = mix(floor_light, 1.0, clamp(u_relief.z, 0.0, 1.0));
    return clamp(mix(1.0, slope / max(level, 0.05), u_relief.w), 0.3, 1.35);
}

void main() {
    // The mesh was generated with coordinates from 0 to EXTENT (8192)
    vec2 pos = a_pos.xy;
    v_uv = pos / 8192.0;

    // Decode the 4 surrounding DEM texels once and share them between elevation and relief shading.
    vec2 coord = (pos * u_dem_tile_coords.x + u_dem_tile_coords.yz) * u_dem_tile_coords.w + 1.5;
    vec2 f = fract(coord);
    ivec2 c = ivec2(floor(coord));
    ivec2 hi = textureSize(u_dem, 0) - 1;
    float tl = dem_texel(u_dem, clamp(c, ivec2(0), hi), u_unpack);
    float tr = dem_texel(u_dem, clamp(c + ivec2(1, 0), ivec2(0), hi), u_unpack);
    float bl = dem_texel(u_dem, clamp(c + ivec2(0, 1), ivec2(0), hi), u_unpack);
    float br = dem_texel(u_dem, clamp(c + ivec2(1, 1), ivec2(0), hi), u_unpack);
    v_elevation = mix(mix(tl, tr, f.x), mix(bl, br, f.x), f.y) * u_exaggeration;

    // Skirt vertices hang below the surface by u_elevation_offset, forming a
    // curtain that hides the cracks between neighbouring tiles at different zoom
    // levels (maplibre-gl-js u_ele_delta). A skirt vertex on an edge with no neighbor tile stays on
    // the surface, so a corner hangs only where both of its edges have one.
    int edges = int(u_skirt_edges);
    bool bare = (pos.y == 0.0 && (edges & 1) == 0) || (pos.x == 8192.0 && (edges & 2) == 0) ||
                (pos.y == 8192.0 && (edges & 4) == 0) || (pos.x == 0.0 && (edges & 8) == 0);
    float ele_delta = a_pos.z == 1.0 && !bare ? u_elevation_offset : 0.0;
    gl_Position = u_matrix * vec4(pos.x, pos.y, v_elevation - ele_delta, 1.0);
    // The view depth, for the distance haze
    v_depth = gl_Position.w;
    v_horizon_distance = gl_Position.w / u_camera_to_center_distance;
    v_relief = u_relief.w > 0.0 ? relief_shade(c, f, hi, tl, tr, bl, br) : 1.0;
    v_sun = u_sun_matrix * vec4(pos, v_elevation, 1.0);
    v_occlusion = (u_occlusion_matrix * vec4(pos, 0.0, 1.0)).xy;
}
)";
    static constexpr const char* fragment = R"(in vec2 v_uv;
in float v_elevation;
in highp float v_depth;
in highp float v_horizon_distance;
in float v_relief;
in highp vec4 v_sun;
in highp vec2 v_occlusion;

layout (std140) uniform TerrainEvaluatedPropsUBO {
    highp vec4 u_unpack;
    highp float u_exaggeration;
    highp float u_elevation_offset;
    lowp float props_pad1;
    lowp float props_pad2;
    highp vec4 u_haze_color; // premultiplied; clear when there is no haze
    highp vec2 u_haze_ramp; // haze = clamp(x - y / view depth, 0, 1)^2
    lowp float props_pad3;
    lowp float props_pad4;
    highp vec4 u_horizon_haze_color; // premultiplied; the ground hazes into it toward the horizon
};

uniform sampler2D u_map;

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


void main() {
    // Sample the map texture (render-to-texture output) for the surface color
    // Note: Y-coordinate is flipped (1.0 - y) to match OpenGL convention
    fragColor = texture(u_map, vec2(v_uv.x, 1.0 - v_uv.y));
    fragColor.rgb *= v_relief;
    // Laid over the drape as over everything draped on it: the drape is premultiplied
    vec4 shade = ground_shade(v_sun, v_occlusion);
    fragColor.rgb = fragColor.rgb * (1.0 - shade.a) + shade.rgb * fragColor.a;

    // Distance haze: past where it begins the ground fades toward the haze color, as gl-js's terrain fog
    // does, to the full color (its alpha) where it ends (the ramp is TerrainLayerTweaker's). A zero
    // ramp leaves the drape as it is.
    highp float haze = clamp(u_haze_ramp.x - u_haze_ramp.y / max(v_depth, 1e-6), 0.0, 1.0);
    haze *= haze;
    fragColor.rgb = fragColor.rgb * (1.0 - u_haze_color.a * haze) + u_haze_color.rgb * (fragColor.a * haze);

    // The draped ground carries flat lines, which cannot fade on their own: the whole surface hazes instead
    fragColor = mix(u_horizon_haze_color, fragColor, horizon_fade(v_horizon_distance));

#if defined(OVERDRAW_INSPECTOR)
    fragColor = vec4(1.0);
#endif
}
)";
};

} // namespace shaders
} // namespace mln
