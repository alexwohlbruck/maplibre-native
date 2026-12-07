// Generated code, do not modify this file!
#pragma once
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::LightPoolShader, gfx::Backend::Type::OpenGL> {
    static constexpr const char* name = "LightPoolShader";
    static constexpr const char* vertex = R"(layout (std140) uniform LightPoolUBO {
    highp mat4 u_matrix;
    highp vec4 u_local[3];
    highp vec4 u_params;
};

layout (location = 0) in vec2 a_corner;
layout (location = 1) in vec4 a_pool;
layout (location = 2) in vec3 a_color;

out highp vec2 v_corner;
out highp vec3 v_color;

// A soft disc of light (the web's `LightPools`): on the ground, drawn from overhead into the lamplight, or facing the
// camera as a lamp's glow when u_params.yz (clip units per unit of the frame) are set
void main() {
    mat3 local = mat3(u_local[0].xyz, u_local[1].xyz, u_local[2].xyz);
    highp vec3 centre = local * a_pool.xyz;
    v_corner = a_corner;
    v_color = a_color;
    if (u_params.y > 0.0) {
        gl_Position = u_matrix * vec4(centre, 1.0);
        gl_Position.xy += a_corner * a_pool.w * u_params.x * u_params.yz;
    } else {
        gl_Position = u_matrix * vec4(centre.xy + a_corner * a_pool.w * u_params.x, 0.0, 1.0);
    }
}
)";
    static constexpr const char* fragment = R"(layout (std140) uniform LightPoolUBO {
    highp mat4 u_matrix;
    highp vec4 u_local[3];
    highp vec4 u_params;
};

in highp vec2 v_corner;
in highp vec3 v_color;

void main() {
    highp float fall = 1.0 - clamp(length(v_corner), 0.0, 1.0);
    fragColor = vec4(v_color * fall * fall, 0.0);
}
)";
};

} // namespace shaders
} // namespace mln
