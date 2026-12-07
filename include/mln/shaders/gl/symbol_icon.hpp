// Generated code, do not modify this file!
#pragma once
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::SymbolIconShader, gfx::Backend::Type::OpenGL> {
    static constexpr const char* name = "SymbolIconShader";
    static constexpr const char* vertex = R"(layout (location = 0) in vec4 a_pos_offset;
layout (location = 1) in vec4 a_data;
layout (location = 2) in vec4 a_pixeloffset;
layout (location = 3) in vec3 a_projected_pos;
layout (location = 4) in float a_fade_opacity;
layout (location = 5) in vec2 a_height_offset;
layout (location = 6) in vec2 a_anchor_offset;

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

layout (std140) uniform SymbolDrawableUBO {
    highp mat4 u_matrix;
    highp mat4 u_label_plane_matrix;
    highp mat4 u_coord_matrix;

    highp vec2 u_texsize;
    highp vec2 u_texsize_icon;

    bool u_is_text_prop;
    bool u_rotate_symbol;
    bool u_pitch_with_map;
    bool u_is_size_zoom_constant;
    bool u_is_size_feature_constant;
    bool u_is_offset;

    highp float u_size_t; // used to interpolate between zoom stops when size is a composite function
    highp float u_size; // used when size is both zoom and feature constant

    // Interpolations
    highp float u_fill_color_t;
    highp float u_halo_color_t;
    highp float u_opacity_t;
    highp float u_halo_width_t;
    highp float u_halo_blur_t;
    highp float u_haze_alpha;
    highp vec2 u_haze_ramp;
    // 3D terrain elevation
    highp vec4 u_dem_coords;
    highp vec4 u_dem_unpack;
    highp float u_dem_dim;
    highp float u_dem_exaggeration;
    lowp float u_dem_enabled;
    lowp float u_depth_enabled;
    // The globe's symbol path (PROJECTION_GLOBE)
    bool u_is_along_line;
    bool u_is_variable_anchor;
    highp float u_pitched_scale;
    highp float u_pad1;
    highp vec2 u_translation;
    highp float u_pad2;
    highp float u_pad3;
};

uniform sampler2D u_dem;
uniform sampler2D u_depth;

layout (std140) uniform SymbolEvaluatedPropsUBO {
    highp vec4 u_text_fill_color;
    highp vec4 u_text_halo_color;
    highp float u_text_opacity;
    highp float u_text_halo_width;
    highp float u_text_halo_blur;
    bool u_anchor_offset_is_map;
    highp vec4 u_icon_fill_color;
    highp vec4 u_icon_halo_color;
    highp float u_icon_opacity;
    highp float u_icon_halo_width;
    highp float u_icon_halo_blur;
    bool u_horizon_fade;
};

out vec2 v_tex;
out float v_fade_opacity;

#ifndef HAS_UNIFORM_u_opacity
layout (location = 7) in lowp vec2 a_opacity;
out lowp float opacity;
#endif

void main() {
    highp float u_opacity = u_is_text_prop ? u_text_opacity : u_icon_opacity;

    #ifndef HAS_UNIFORM_u_opacity
opacity = unpack_mix_vec2(a_opacity, u_opacity_t);
#else
lowp float opacity = u_opacity;
#endif

    vec2 a_pos = a_pos_offset.xy;
    vec2 a_offset = a_pos_offset.zw;

    vec2 a_tex = a_data.xy;
    vec2 a_size = a_data.zw;

    float a_size_min = floor(a_size[0] * 0.5);
    vec2 a_pxoffset = a_pixeloffset.xy;
    vec2 a_minFontScale = a_pixeloffset.zw / 256.0;

    highp float segment_angle = -a_projected_pos[2];
    float size;

    if (!u_is_size_zoom_constant && !u_is_size_feature_constant) {
        size = mix(a_size_min, a_size[1], u_size_t) / 128.0;
    } else if (u_is_size_zoom_constant && !u_is_size_feature_constant) {
        size = a_size_min / 128.0;
    } else {
        size = u_size;
    }

    // Its height offset, over the terrain or (a_height_offset.y = 0) over sea level
    float ground_ele = get_elevation(a_pos, u_dem, u_dem_coords, u_dem_unpack, u_dem_dim, u_dem_exaggeration, u_dem_enabled);
    float ele = a_height_offset.x + a_height_offset.y * ground_ele;
#ifdef PROJECTION_GLOBE
    vec2 translated_a_pos = a_pos + u_translation;
    vec4 projectedPoint = projectTileWithElevation(translated_a_pos, ele);
#else
    vec4 projectedPoint = u_matrix * vec4(a_pos, ele, 1);
#endif
    highp float camera_to_anchor_distance = projectedPoint.w;
    // See comments in symbol_sdf.vertex
    highp float distance_ratio = u_pitch_with_map ?
        camera_to_anchor_distance / u_camera_to_center_distance :
        u_camera_to_center_distance / camera_to_anchor_distance;
    highp float perspective_ratio = clamp(
            0.5 + 0.5 * distance_ratio,
            0.0, // Prevents oversized near-field symbols in pitched/overzoomed tiles
            4.0);

    if (!u_is_offset) {
        size *= perspective_ratio;
    }

    float fontScale = u_is_text_prop ? size / 24.0 : size;

    highp float symbol_rotation = 0.0;
    if (u_rotate_symbol) {
        // See comments in symbol_sdf.vertex
#ifdef PROJECTION_GLOBE
        vec4 offsetProjectedPoint = projectTileWithElevation(translated_a_pos + vec2(1, 0), ele);
#else
        vec4 offsetProjectedPoint = u_matrix * vec4(a_pos + vec2(1, 0), ele, 1);
#endif

        vec2 a = projectedPoint.xy / projectedPoint.w;
        vec2 b = offsetProjectedPoint.xy / offsetProjectedPoint.w;

        symbol_rotation = atan((b.y - a.y) / u_aspect_ratio, b.x - a.x);
    }

    highp float angle_sin = sin(segment_angle + symbol_rotation);
    highp float angle_cos = cos(segment_angle + symbol_rotation);
    mat2 rotation_matrix = mat2(angle_cos, -1.0 * angle_sin, angle_sin, angle_cos);

#ifdef PROJECTION_GLOBE
    vec4 projected_pos;
    if (u_is_along_line || u_is_variable_anchor) {
        projected_pos = vec4(a_projected_pos.xy, 0.0, 1.0);
    } else if (u_pitch_with_map) {
        projected_pos = u_label_plane_matrix * vec4(a_projected_pos.xy + u_translation, 0.0, 1.0);
    } else {
        projected_pos = u_label_plane_matrix * projectTileWithElevation(a_projected_pos.xy + u_translation, ele);
    }
    float z = float(u_pitch_with_map) * projected_pos.z / projected_pos.w;

    float projectionScaling = 1.0;
    if (u_pitch_with_map) {
        float anchor_pos_tile_y = (u_coord_matrix * vec4(projected_pos.xy / projected_pos.w, z, 1.0)).y;
        projectionScaling = mix(projectionScaling, 1.0 / circumferenceRatioAtTileY(anchor_pos_tile_y) * u_pitched_scale, u_projection_transition);
    }

    gl_Position = u_coord_matrix * vec4(projected_pos.xy / projected_pos.w + rotation_matrix * (a_offset / 32.0 * max(a_minFontScale, fontScale) + a_pxoffset / 16.0) * projectionScaling, z, 1.0);
    if (u_pitch_with_map) {
        gl_Position = projectTileWithElevation(gl_Position.xy, gl_Position.z);
    }
#else
    vec4 projected_pos = u_label_plane_matrix * vec4(a_projected_pos.xy, ele, 1.0);
    float z = float(u_pitch_with_map) * projected_pos.z / projected_pos.w;
    // symbol-anchor-offset, outside the glyph rotation. Map alignment turns it with the map: a probe one
    // tile unit along it finds its screen direction. A label pitched with the map is map-aligned already.
    vec2 anchor_shift = a_anchor_offset / 16.0;
    if (u_anchor_offset_is_map && !u_pitch_with_map) {
        highp float anchor_shift_len = length(anchor_shift);
        if (anchor_shift_len > 0.0) {
            vec4 anchorOffsetProjectedPoint = u_matrix * vec4(a_pos + anchor_shift / anchor_shift_len, ele, 1);
            vec2 sa = projectedPoint.xy / projectedPoint.w;
            vec2 sb = anchorOffsetProjectedPoint.xy / anchorOffsetProjectedPoint.w;
            highp float anchor_shift_angle = atan((sb.y - sa.y) / u_aspect_ratio, sb.x - sa.x);
            anchor_shift = vec2(cos(anchor_shift_angle), -sin(anchor_shift_angle)) * anchor_shift_len;
        }
    }
    gl_Position = u_coord_matrix * vec4(projected_pos.xy / projected_pos.w + rotation_matrix * (a_offset / 32.0 * max(a_minFontScale, fontScale) + a_pxoffset / 16.0) + anchor_shift, z, 1.0);
#endif

    v_tex = a_tex / u_texsize;
    vec2 fade_opacity = unpack_opacity(a_fade_opacity);
    float fade_change = fade_opacity[1] > 0.5 ? u_symbol_fade_change : -u_symbol_fade_change;
    v_fade_opacity = max(0.0, min(1.0, fade_opacity[0] + fade_change));
    v_fade_opacity *= calculate_visibility(ele < ground_ele ? u_matrix * vec4(a_pos, ground_ele, 1) : projectedPoint, u_depth, u_depth_enabled, u_units_to_pixels.y);
    // Over ground the distance haze has taken, the symbol goes with the ground (terrain.fragment.glsl)
    highp float haze = clamp(u_haze_ramp.x - u_haze_ramp.y / max(projectedPoint.w, 1e-6), 0.0, 1.0);
    v_fade_opacity *= 1.0 - u_haze_alpha * haze * haze;
    if (u_horizon_fade) {
        // Toward the horizon the symbol fades out; faded under 0.1 opacity it is dropped, as in GL JS
        v_fade_opacity *= horizon_fade(projectedPoint.w / u_camera_to_center_distance);
        if (opacity * v_fade_opacity < 0.1) {
            gl_Position = vec4(-2.0, -2.0, -2.0, 1.0);
        }
    }
}
)";
    static constexpr const char* fragment = R"(uniform sampler2D u_texture;

layout (std140) uniform SymbolTilePropsUBO {
    bool u_is_text;
    bool u_is_halo;
    highp float u_gamma_scale;
    lowp float tileprops_pad1;
};

layout (std140) uniform SymbolEvaluatedPropsUBO {
    highp vec4 u_text_fill_color;
    highp vec4 u_text_halo_color;
    highp float u_text_opacity;
    highp float u_text_halo_width;
    highp float u_text_halo_blur;
    bool u_anchor_offset_is_map;
    highp vec4 u_icon_fill_color;
    highp vec4 u_icon_halo_color;
    highp float u_icon_opacity;
    highp float u_icon_halo_width;
    highp float u_icon_halo_blur;
    bool u_horizon_fade;
};

in vec2 v_tex;
in float v_fade_opacity;

#ifndef HAS_UNIFORM_u_opacity
in lowp float opacity;
#endif

void main() {
    highp float u_opacity = u_is_text ? u_text_opacity : u_icon_opacity;

    #ifdef HAS_UNIFORM_u_opacity
lowp float opacity = u_opacity;
#endif

    lowp float alpha = opacity * v_fade_opacity;
    fragColor = texture(u_texture, v_tex) * alpha;

#ifdef OVERDRAW_INSPECTOR
    fragColor = vec4(1.0);
#endif
}
)";
};

} // namespace shaders
} // namespace mln
