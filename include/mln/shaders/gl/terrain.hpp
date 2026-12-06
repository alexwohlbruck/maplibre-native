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

// The light on the slope here against the light on flat ground, as the extrusions are lit, by the relief's strength.
float relief_shade(vec2 pos) {
    const float reach = 128.0;
    float w = u_dem_tile_coords.w;
    highp float dx = get_elevation(pos + vec2(reach, 0.0), u_dem, u_dem_tile_coords, u_unpack, w, u_exaggeration, 1.0) -
                     get_elevation(pos - vec2(reach, 0.0), u_dem, u_dem_tile_coords, u_unpack, w, u_exaggeration, 1.0);
    highp float dy = get_elevation(pos + vec2(0.0, reach), u_dem, u_dem_tile_coords, u_unpack, w, u_exaggeration, 1.0) -
                     get_elevation(pos - vec2(0.0, reach), u_dem, u_dem_tile_coords, u_unpack, w, u_exaggeration, 1.0);
    highp vec3 n = normalize(vec3(-dx, -dy, 2.0 * reach * u_relief_unit_metres));
    float floor_light = 1.0 - u_relief_intensity;
    float slope = mix(floor_light, 1.0, clamp(dot(n, u_relief.xyz), 0.0, 1.0));
    float level = mix(floor_light, 1.0, clamp(u_relief.z, 0.0, 1.0));
    return clamp(mix(1.0, slope / max(level, 0.05), u_relief.w), 0.3, 1.5);
}

void main() {
    // The mesh was generated with coordinates from 0 to EXTENT (8192)
    vec2 pos = a_pos.xy;
    v_uv = pos / 8192.0;

    // Decode the DEM and interpolate in meters via the shared prelude helper
    // (the packed Terrain-RGB/Terrarium DEM cannot be hardware-filtered, so it is
    // sampled NEAREST and interpolated after decoding, matching maplibre-gl-js and
    // the elevated layers). Map into the bound DEM tile; an ancestor tile is bound
    // as a fallback while this tile's own DEM loads. dem_coords.w = DEM dimension.
    v_elevation = get_elevation(pos, u_dem, u_dem_tile_coords, u_unpack,
                                u_dem_tile_coords.w, u_exaggeration, 1.0);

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
    v_relief = u_relief.w > 0.0 ? relief_shade(pos) : 1.0;
}
)";
    static constexpr const char* fragment = R"(in vec2 v_uv;
in float v_elevation;
in highp float v_depth;
in highp float v_horizon_distance;
in float v_relief;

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

void main() {
    // Sample the map texture (render-to-texture output) for the surface color
    // Note: Y-coordinate is flipped (1.0 - y) to match OpenGL convention
    fragColor = texture(u_map, vec2(v_uv.x, 1.0 - v_uv.y));
    fragColor.rgb *= v_relief;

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
