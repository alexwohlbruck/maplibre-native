// Generated code, do not modify this file!
#pragma once
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::DeckCastShader, gfx::Backend::Type::OpenGL> {
    static constexpr const char* name = "DeckCastShader";
    static constexpr const char* vertex = R"(layout (std140) uniform DeckCastUBO {
    highp mat4 u_matrix;
    highp vec4 u_params;
};

layout (location = 0) in vec3 a_position;
layout (location = 5) in float a_lift;

// A deck where it is drawn, into the sun's depth (the web's `MeshShadow`)
void main() {
    bool lifted = u_params.y > 0.5;
    float scale = u_params.x;
    gl_Position = u_matrix * vec4(a_position.xy, lifted ? a_position.z + (scale - 1.0) * a_lift : a_position.z * scale, 1.0);
}
)";
    static constexpr const char* fragment = R"(layout (std140) uniform DeckCastUBO {
    highp mat4 u_matrix;
    highp vec4 u_params;
};

void main() {
    fragColor = vec4(1.0);
}
)";
};

} // namespace shaders
} // namespace mln
