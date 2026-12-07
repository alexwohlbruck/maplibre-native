// Generated code, do not modify this file!
#pragma once
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::VehiclePuckShader, gfx::Backend::Type::OpenGL> {
    static constexpr const char* name = "VehiclePuckShader";
    static constexpr const char* vertex = R"(layout (std140) uniform VehiclePuckDrawableUBO {
    highp mat4 puck_matrix;
    highp vec4 puck_frame;
    highp vec4 puck_paint;
    highp vec4 puck_light;
    highp vec4 puck_size;
};

layout (location = 0) in vec3 a_position;
layout (location = 1) in vec3 a_normal;
layout (location = 2) in vec3 a_color;
layout (location = 3) in float a_paint;

out highp vec3 v_color;
out highp vec2 v_uv;

// The web's VehicleLayer: the model turned to its heading and scaled, lit by a fixed light and the sky; or, with
// puck_frame.w set, its shadow, a quad whose corners are a_position.xy
void main() {
    highp float c = puck_frame.x;
    highp float s = puck_frame.y;
    highp float k = puck_frame.z;
    if (puck_frame.w > 0.5) {
        highp vec2 p = a_position.xy * puck_size.xy;
        v_uv = a_position.xy;
        v_color = vec3(0.0);
        gl_Position = puck_matrix * vec4((p.x * c + p.y * s) * k, (p.x * s - p.y * c) * k, 0.0, 1.0);
        return;
    }
    highp vec3 p = a_position;
    highp vec3 n = vec3(a_normal.x * c + a_normal.y * s, -a_normal.x * s + a_normal.y * c, a_normal.z);
    highp float sun = dot(n, puck_light.xyz) * 0.5 + 0.5;
    highp float sky = n.z * 0.5 + 0.5;
    highp vec3 base = mix(a_color, puck_paint.xyz, a_paint);
    v_color = base * mix(0.5, 1.0, mix(sun, sky, 0.45));
    v_uv = vec2(0.0);
    gl_Position = puck_matrix * vec4((p.x * c + p.y * s) * k, (p.x * s - p.y * c) * k, p.z * k, 1.0);
}
)";
    static constexpr const char* fragment = R"(layout (std140) uniform VehiclePuckDrawableUBO {
    highp mat4 puck_matrix;
    highp vec4 puck_frame;
    highp vec4 puck_paint;
    highp vec4 puck_light;
    highp vec4 puck_size;
};

in highp vec3 v_color;
in highp vec2 v_uv;

void main() {
    if (puck_frame.w > 0.5) {
        highp float a = 0.34 * (1.0 - smoothstep(0.45, 1.0, length(v_uv)));
        fragColor = vec4(0.0, 0.0, 0.0, a);
        return;
    }
    fragColor = vec4(pow(v_color, vec3(1.0 / 2.2)), 1.0);
}
)";
};

} // namespace shaders
} // namespace mln
