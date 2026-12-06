// Generated code, do not modify this file!
#pragma once
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::ShadingBlurShader, gfx::Backend::Type::OpenGL> {
    static constexpr const char* name = "ShadingBlurShader";
    static constexpr const char* vertex = R"(layout (location = 0) in vec2 a_pos;

out vec2 v_uv;

void main() {
    v_uv = a_pos;
    gl_Position = vec4(a_pos * 2.0 - 1.0, 0.0, 1.0);
}
)";
    static constexpr const char* fragment = R"(layout (std140) uniform ShadingBlurUBO {
    highp vec2 u_step; // the step between taps in uv, along the axis blurred
    highp vec2 u_blur; // the blur's sigma in steps, and the mip level read
};

uniform sampler2D u_image;

in highp vec2 v_uv;

// One axis of the gaussian that softens a map drawn from overhead: footprints into ground occlusion, lamps into pools
void main() {
    highp vec4 sum = vec4(0.0);
    highp float weight = 0.0;
    for (int i = -8; i <= 8; i++) {
        highp float w = exp(-0.5 * float(i * i) / (u_blur.x * u_blur.x));
        sum += w * textureLod(u_image, v_uv + float(i) * u_step, u_blur.y);
        weight += w;
    }
    fragColor = sum / weight;
}
)";
};

} // namespace shaders
} // namespace mln
