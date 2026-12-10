out vec2 v_uv;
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
