// Generated code, do not modify this file!
#pragma once
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::LandmarkGlowShader, gfx::Backend::Type::OpenGL> {
    static constexpr const char* name = "LandmarkGlowShader";
    static constexpr const char* vertex = R"(layout (std140) uniform LandmarkGlowUBO {
    highp mat4 u_matrix;
    highp vec4 u_local[3];
    highp vec4 u_glow;
    highp vec4 u_params;
};

layout (location = 0) in vec2 a_corner;
layout (location = 1) in vec3 a_centre;
layout (location = 2) in vec3 a_u;
layout (location = 3) in vec3 a_v;
layout (location = 4) in vec4 a_glow;
layout (location = 5) in vec2 a_kind;

out highp vec2 v_at;
flat out highp vec2 v_half;
flat out highp float v_margin;
flat out highp vec4 v_glow;
flat out highp float v_disc;

// A lit door's glow (the web's GLOW_VS), or a lit sign's halo card (HALO_VS), pulled toward the camera
void main() {
    mat3 local = mat3(u_local[0].xyz, u_local[1].xyz, u_local[2].xyz);
    highp mat4 m = u_matrix;
    highp vec3 centre = local * a_centre;
    highp vec3 right = normalize(vec3(m[0][0], m[1][0], m[2][0]));
    highp vec3 up = normalize(vec3(m[0][1], m[1][1], m[2][1]));
    highp vec3 away = normalize(vec3(m[0][3], m[1][3], m[2][3]));
    if (u_params.x < 0.5) {
        // A door below the flat map's ground is not drawn, so neither is its glow
        if (centre.z < u_params.z - 0.5) {
            gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
            return;
        }
        highp float radius = u_params.y;
        highp vec3 p = centre + (right * a_corner.x + up * a_corner.y - away) * radius;
        v_at = a_corner;
        v_half = vec2(0.0);
        v_margin = 1.0;
        v_glow = vec4(u_glow.rgb, u_glow.a);
        v_disc = 1.0;
        gl_Position = u_matrix * vec4(p, 1.0);
        return;
    }
    highp vec3 du = local * a_u, dv = local * a_v;
    highp vec2 extent = vec2(length(du), length(dv));
    bool disc = a_kind.y > 0.5;
    if (disc) {
        du = right;
        dv = up;
        extent = vec2(extent.x);
    } else {
        du /= max(extent.x, 1e-4);
        dv /= max(extent.y, 1e-4);
    }
    highp float margin = a_glow.w * length(local[0]);
    highp vec2 reach = extent + margin;
    highp vec3 p = centre + du * a_corner.x * reach.x + dv * a_corner.y * reach.y - away * (disc ? extent.x : 0.5);
    v_at = a_corner * reach;
    v_half = extent;
    v_margin = margin;
    v_glow = vec4(a_glow.rgb, a_kind.x * u_glow.a);
    v_disc = a_kind.y;
    gl_Position = u_matrix * vec4(p, 1.0);
}
)";
    static constexpr const char* fragment = R"(layout (std140) uniform LandmarkGlowUBO {
    highp mat4 u_matrix;
    highp vec4 u_local[3];
    highp vec4 u_glow;
    highp vec4 u_params;
};

in highp vec2 v_at;
flat in highp vec2 v_half;
flat in highp float v_margin;
flat in highp vec4 v_glow;
flat in highp float v_disc;

void main() {
    highp float d = u_params.x < 0.5 ? length(v_at)
        : v_disc > 0.5 ? max(length(v_at) - v_half.x, 0.0) : length(max(abs(v_at) - v_half, 0.0));
    highp float fall = 1.0 - clamp(d / v_margin, 0.0, 1.0);
    highp float a = v_glow.a * fall * fall;
    // Added onto what is behind it
    fragColor = vec4(v_glow.rgb * a, 0.0);
}
)";
};

} // namespace shaders
} // namespace mln
