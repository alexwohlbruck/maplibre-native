// Generated code, do not modify this file!
#pragma once
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::LandmarkCastShader, gfx::Backend::Type::OpenGL> {
    static constexpr const char* name = "LandmarkCastShader";
    static constexpr const char* vertex = R"(// The landmark layer's blocks (landmark_layer_ubo.hpp), shared by the draw and cast programs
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


out highp vec2 v_uv;
out highp float v_above;

// The model where it stands, into the sun's depth or the overhead occlusion: no light; lamps cast nothing
void main() {
    int m = int(a_material);
    v_uv = a_uv;
    highp vec3 p = (u_node * vec4(a_position, 1.0)).xyz;
    highp vec3 q = landmark_local() * p;
    v_above = (p.y - landmark_ground_under(p.xz) - u_place.x) * u_place.z;
    gl_Position = u_matrix * vec4(q, 1.0);
    if (u_emissions[m].a == 2.0) gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
}
)";
    static constexpr const char* fragment = R"(// The landmark layer's blocks (landmark_layer_ubo.hpp), shared by the draw and cast programs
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


uniform sampler2D u_mask;

in highp vec2 v_uv;
in highp float v_above;

void main() {
    // The occlusion seeds the low slab of a model, as the buildings' footprints do
    if (u_draw.w > 0.5 && v_above < -0.5) discard;
    if (u_draw.y >= 0.0) {
        highp float a = texture(u_mask, v_uv).a;
        highp vec2 texels = v_uv * vec2(textureSize(u_mask, 0));
        highp vec2 d = max(abs(dFdx(texels)), abs(dFdy(texels)));
        a *= 1.0 + max(0.0, log2(max(d.x, d.y))) * 0.3;
        if (a < u_draw.y) discard;
    }
    fragColor = u_draw.w > 0.5 ? vec4(1.0 - smoothstep(6.0, 20.0, v_above)) : vec4(0.0);
}
)";
};

} // namespace shaders
} // namespace mln
