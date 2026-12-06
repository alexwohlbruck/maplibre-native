// Generated code, do not modify this file!
#pragma once
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::TunnelShader, gfx::Backend::Type::OpenGL> {
    static constexpr const char* name = "TunnelShader";
    static constexpr const char* vertex = R"(layout (std140) uniform TunnelDrawableUBO {
    highp mat4 u_matrix;
    highp vec4 u_light;
};

layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec3 a_normal;
layout(location = 2) in vec3 a_color;

out vec3 v_color;

void main() {
    vec3 n = normalize(a_normal);
    float sun = dot(n, u_light.xyz) * 0.5 + 0.5;
    float sky = n.z * 0.5 + 0.5;
    float lit = mix(0.62, 1.0, mix(sun, sky, 0.6));
    v_color = a_color * mix(max(lit, n.z), 1.0, smoothstep(0.85, 0.95, n.z));
    gl_Position = u_matrix * vec4(a_pos, 1.0);
}
)";
    static constexpr const char* fragment = R"(layout (std140) uniform TunnelDrawableUBO {
    highp mat4 u_matrix;
    highp vec4 u_light;
};

in vec3 v_color;

void main() {
    fragColor = vec4(v_color, 1.0);
}
)";
};

} // namespace shaders
} // namespace mln
