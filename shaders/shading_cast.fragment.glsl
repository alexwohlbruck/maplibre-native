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

in highp vec3 v_lit;

#include "_shading_ubo.glsl"
#include "_facade.glsl"

void main() {
    // What a lit building spills on the ground, into the lamplight's alpha; otherwise its footprint
    fragColor = u_lit > 0.0 ? vec4(0.0, 0.0, 0.0, clamp(wall_light(v_lit.y, v_lit.x, v_lit.z), 0.0, 1.0)) : vec4(1.0);
}
