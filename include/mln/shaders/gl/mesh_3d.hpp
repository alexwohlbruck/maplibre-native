// Generated code, do not modify this file!
#pragma once
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::Mesh3DShader, gfx::Backend::Type::OpenGL> {
    static constexpr const char* name = "Mesh3DShader";
    static constexpr const char* vertex = R"(layout (std140) uniform Mesh3DDrawableUBO {
    highp mat4 mesh_matrix;
    highp vec4 mesh_color;
    highp vec4 mesh_params;
};

layout (location = 0) in vec3 a_position;
layout (location = 1) in vec2 a_uv;

out highp vec2 v_uv;

// A 3D tile's mesh in its anchor's metres; or, with mesh_params.x set, a quad over the screen that resets the depth
void main() {
    v_uv = a_uv;
    gl_Position = mesh_params.x > 0.5 ? vec4(a_position.xy, 0.0, 1.0) : mesh_matrix * vec4(a_position, 1.0);
}
)";
    static constexpr const char* fragment = R"(layout (std140) uniform Mesh3DDrawableUBO {
    highp mat4 mesh_matrix;
    highp vec4 mesh_color;
    highp vec4 mesh_params;
};

uniform sampler2D u_image;

in highp vec2 v_uv;

// Unlit: the photogrammetry carries its light
void main() {
    fragColor = vec4(texture(u_image, v_uv).rgb * mesh_color.rgb, 1.0);
}
)";
};

} // namespace shaders
} // namespace mln
