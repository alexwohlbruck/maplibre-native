// Generated code, do not modify this file!
#pragma once
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::ObjectCastShader, gfx::Backend::Type::OpenGL> {
    static constexpr const char* name = "ObjectCastShader";
    static constexpr const char* vertex = R"(layout (std140) uniform ObjectCastUBO {
    highp mat4 u_matrix;
};

layout (location = 0) in vec3 a_position;
layout (location = 1) in vec3 a_normal;
layout (location = 2) in vec3 a_offset;
layout (location = 3) in vec4 a_shape;
layout (location = 4) in vec2 a_look;
layout (location = 5) in vec2 a_slope;

// The object where it stands: the object shader without its light, flutter or growth, so a cached map is never
// caught mid-entrance.
void main() {
    float c = cos(a_shape.z);
    float s = sin(a_shape.z);
    vec3 p = vec3(a_position.x * a_shape.w, -a_position.z, a_position.y);
    p = vec3(p.x * c - p.y * s, p.x * s + p.y * c, p.z);
    vec2 across = p.xy * a_shape.y;
    gl_Position = u_matrix * vec4(a_offset + vec3(across, p.z * a_shape.x + dot(a_slope, across)), 1.0);
}
)";
    static constexpr const char* fragment = R"(layout (std140) uniform ObjectCastUBO {
    highp mat4 u_matrix;
};

void main() {
    fragColor = vec4(1.0);
}
)";
};

} // namespace shaders
} // namespace mln
