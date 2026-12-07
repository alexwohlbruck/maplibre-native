// Generated code, do not modify this file!
#pragma once
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::ObjectShader, gfx::Backend::Type::OpenGL> {
    static constexpr const char* name = "ObjectShader";
    static constexpr const char* vertex = R"(layout (std140) uniform ObjectPropsUBO {
    highp mat4 u_matrix;
    highp mat4 u_sun_light;
    highp mat4 u_light_uv;
    highp vec4 u_light;
    highp vec4 u_clock;
    highp vec4 u_shadow;
    highp vec4 u_flags;
};

layout (std140) uniform ObjectDrawableUBO {
    highp vec4 u_color;
    highp vec4 u_color_alt;
    highp vec4 u_occlusion;
    highp vec4 u_flutter;
};

layout (location = 0) in vec3 a_position;
layout (location = 1) in vec3 a_normal;
// Per instance: mercator position about the layer's origin; height and lateral scale in mercator units, heading
// and stretch along x; shade and tint; the ground's rise east and south; birth and death on the layer's clock.
layout (location = 2) in vec3 a_offset;
layout (location = 3) in vec4 a_shape;
layout (location = 4) in vec2 a_look;
layout (location = 5) in vec2 a_slope;
layout (location = 6) in vec2 a_life;

uniform highp sampler2D u_ramps;

out vec3 v_color;
out float v_leaf;
out vec3 v_grain;
out vec4 v_sun;
out float v_facing;

const float GROW_SECONDS = 0.45;
const int RAMP = 48;
const int STOPS = 6;
const float PHASE_SPREAD = 13.0 / 365.0;

float growth(vec2 life) {
    float t = clamp((u_clock.y - life.x) / GROW_SECONDS, 0.0, 1.0);
    float gone = clamp((u_clock.y - life.y) / GROW_SECONDS, 0.0, 1.0);
    return (1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t)) * (1.0 - gone * gone);
}

vec4 rampStep(int step, int row, float tint) {
    float x = tint * float(STOPS - 1);
    int k = min(int(floor(x)), STOPS - 2);
    vec4 from = texelFetch(u_ramps, ivec2(step, row + k), 0);
    return mix(from, texelFetch(u_ramps, ivec2(step, row + k + 1), 0), x - float(k));
}

void main() {
    float shade = a_look.x;
    float tint = a_look.y;
    float c = cos(a_shape.z);
    float s = sin(a_shape.z);
    int row = int(u_color.w);

    vec3 m = a_position;
    vec4 day = vec4(0.0, 0.0, 0.0, 1.0);
    bool seasonal = row >= 0;
    if (seasonal) {
        // Each plant a few days early or late; see `phaseOf`.
        float phase = fract(tint * 7.13 + shade * 13.7);
        float at = fract(u_clock.z + (phase - 0.5) * 2.0 * PHASE_SPREAD) * float(RAMP);
        int i = int(floor(at)) % RAMP;
        day = mix(rampStep(i, row, tint), rampStep((i + 1) % RAMP, row, tint), fract(at));
        // A crown filling out or thinning draws in toward its middle as well as opening up.
        if (u_occlusion.z > 0.0) m = mix(vec3(0.0, (u_occlusion.x + u_occlusion.y) * 0.5, 0.0), m, mix(0.6, 1.0, day.a));
    }
    if (u_flutter.x > 0.0) {
        float along = clamp((m.x - u_flutter.y) / u_flutter.z, 0.0, 1.0);
        m.z += u_flutter.x * along * sin(u_clock.x * 6.0 - along * 5.0 + a_shape.z * 7.0);
    }
    // glTF is Y-up and the map Z-up; a rotation, so it keeps the models' winding.
    vec3 p = vec3(m.x * a_shape.w, -m.z, m.y);
    vec3 n = vec3(a_normal.x, -a_normal.z, a_normal.y);
    p = vec3(p.x * c - p.y * s, p.x * s + p.y * c, p.z);
    n = vec3(n.x * c - n.y * s, n.x * s + n.y * c, n.z);

    float grown = growth(a_life);
    vec2 across = p.xy * a_shape.y * mix(0.4, 1.0, grown);
    vec3 world = a_offset + vec3(across, p.z * a_shape.x * grown + dot(a_slope, across));

    vec3 unit = normalize(n);
    // Half-lambert sun, weighted toward sky light, so up is bright and down dark whatever the sun does.
    float sun = dot(unit, u_light.xyz) * 0.5 + 0.5;
    float sky = unit.z * 0.5 + 0.5;
    float lit = mix(sun, sky, u_occlusion.z > 0.0 ? 0.85 : 0.65);
    float rise = clamp((a_position.y - u_occlusion.x) / max(u_occlusion.y - u_occlusion.x, 1e-4), 0.0, 1.0);
    float occlusion = mix(1.0 - u_occlusion.z, 1.0, smoothstep(0.0, 1.0, rise));
    vec3 base = mix(u_color.rgb, u_color_alt.rgb, tint);
    v_leaf = day.a * smoothstep(0.0, 0.5, grown);
    if (seasonal) base = day.rgb;
    v_grain = a_position * 8.0 + a_shape.z * 17.0;
    v_color = base * shade * occlusion * mix(u_light.w, 1.0, lit);
    v_color = mix(v_color, base, u_occlusion.w);
    v_facing = dot(unit, u_light.xyz);
    v_sun = u_sun_light * vec4(world, 1.0);

    gl_Position = u_matrix * vec4(world, 1.0);
}
)";
    static constexpr const char* fragment = R"(layout (std140) uniform ObjectPropsUBO {
    highp mat4 u_matrix;
    highp mat4 u_sun_light;
    highp mat4 u_light_uv;
    highp vec4 u_light;
    highp vec4 u_clock;
    highp vec4 u_shadow;
    highp vec4 u_flags;
};

layout (std140) uniform ObjectDrawableUBO {
    highp vec4 u_color;
    highp vec4 u_color_alt;
    highp vec4 u_occlusion;
    highp vec4 u_flutter;
};

in highp vec3 v_color;
in highp float v_leaf;
in highp vec3 v_grain;
in highp vec4 v_sun;
in highp float v_facing;

highp float hash3(highp vec3 p) {
    return fract(sin(dot(p, vec3(127.1, 311.7, 74.7))) * 43758.5453);
}

// Smooth value noise over the model, so a thinning crown loses whole clumps rather than pixels.
highp float clumps(highp vec3 p) {
    highp vec3 i = floor(p);
    highp vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    highp float a = mix(mix(hash3(i), hash3(i + vec3(1, 0, 0)), f.x), mix(hash3(i + vec3(0, 1, 0)), hash3(i + vec3(1, 1, 0)), f.x), f.y);
    highp float b = mix(mix(hash3(i + vec3(0, 0, 1)), hash3(i + vec3(1, 0, 1)), f.x), mix(hash3(i + vec3(0, 1, 1)), hash3(i + vec3(1, 1, 1)), f.x), f.y);
    return mix(a, b, f.z);
}

void main() {
    highp float cover = u_color_alt.w > 0.0 ? hash3(vec3(floor(gl_FragCoord.xy), 0.0)) : clumps(v_grain);
    if (v_leaf < 0.999 && cover > v_leaf) discard;
    highp vec3 color = v_color;
    fragColor = vec4(color * u_flags.x, u_flags.x);
}
)";
};

} // namespace shaders
} // namespace mln
