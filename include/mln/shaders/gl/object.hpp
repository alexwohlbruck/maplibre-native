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
    highp vec4 u_lighting;
    highp vec4 u_clock;
    highp vec4 u_shadow;
    highp vec4 u_flags;
};

layout (std140) uniform ObjectDrawableUBO {
    highp vec4 u_color;
    highp vec4 u_color_alt;
    highp vec4 u_crown;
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
out vec3 v_base;
out vec3 v_lamp_base;
out vec3 v_light;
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
        if (u_crown.z > 0.0) m = mix(vec3(0.0, (u_crown.x + u_crown.y) * 0.5, 0.0), m, mix(0.6, 1.0, day.a));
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
    float sun = dot(unit, u_lighting.xyz) * 0.5 + 0.5;
    float sky = unit.z * 0.5 + 0.5;
    float lit = mix(sun, sky, u_crown.z > 0.0 ? 0.85 : 0.65);
    float rise = clamp((a_position.y - u_crown.x) / max(u_crown.y - u_crown.x, 1e-4), 0.0, 1.0);
    float occlusion = mix(1.0 - u_crown.z, 1.0, smoothstep(0.0, 1.0, rise));
    vec3 base = mix(u_color.rgb, u_color_alt.rgb, tint);
    v_leaf = day.a * smoothstep(0.0, 0.5, grown);
    if (seasonal) base = day.rgb;
    v_grain = a_position * 8.0 + a_shape.z * 17.0;
    v_color = base * shade * occlusion * mix(u_lighting.w, 1.0, lit);
    v_base = base;
    // The lamplight reaching it, read where it stands and faded by its height over the ground
    v_lamp_base = base * shade + 0.06;
    v_light = vec3((u_light_uv * vec4(world.xy, 0.0, 1.0)).xy, (world.z - a_offset.z) / u_clock.w);
    v_facing = dot(unit, u_lighting.xyz);
    v_sun = u_sun_light * vec4(world, 1.0);

    gl_Position = u_matrix * vec4(world, 1.0);
}
)";
    static constexpr const char* fragment = R"(layout (std140) uniform ObjectPropsUBO {
    highp mat4 u_matrix;
    highp mat4 u_sun_light;
    highp mat4 u_light_uv;
    highp vec4 u_lighting;
    highp vec4 u_clock;
    highp vec4 u_shadow;
    highp vec4 u_flags;
};

layout (std140) uniform ObjectDrawableUBO {
    highp vec4 u_color;
    highp vec4 u_color_alt;
    highp vec4 u_crown;
    highp vec4 u_flutter;
};

// The map's shading (RenderShading), read alike by every receiver
layout (std140) uniform ShadingUBO {
    highp vec4 u_sun; // strength (0 with no sun map), a texel in uv, the depth a texel spans, unused
    highp vec4 u_occlusion_ground; // occlusion strength (0 with none) and power, ground slope to the light, ground shadow darkness
    highp vec4 u_shadow_color; // rgb, unused
    highp vec4 u_light; // the spill's colour at the lamplight's strength, and that strength (0 by day)
    highp vec4 u_shade; // wall foot darkness, its share of the wall, roofline edge darkness, its width in device px
    highp vec4 u_sun_tint; // rgb, how much lighter a wall's top is than its foot
    highp vec4 u_sky_tint; // rgb, how much lighter a roof is than the walls
    highp vec4 u_shade_flags; // extrusions shaded (1 or 0), facades (1 or 0), metres up a wall lamplight fades over, unused
    highp vec4 u_glass; // facade glass rgb, how much of it is the glass's own colour
    highp vec4 u_window_light; // rgb, window glow
    highp vec4 u_facade; // night (1 lights windows), share of lit buildings, unused, unused
};


uniform highp sampler2DShadow u_sun_shadow;
uniform sampler2D u_occlusion;
// The lamplight from overhead, at the occlusion's coordinates: rgb what lamps throw, a what lit buildings spill
uniform sampler2D u_lights;

// 0 lit to 1 in the sun's shadow, for a point in the sun's clip space on a surface at `slope` to the light
float sun_shade(highp vec4 p, highp float slope) {
    if (u_sun.x <= 0.0) return 0.0;
    highp vec3 c = p.xyz / p.w * 0.5 + 0.5;
    highp vec2 edge = abs(c.xy * 2.0 - 1.0);
    highp float reach = max(edge.x, edge.y);
    if (reach >= 1.0 || c.z > 1.0) return 0.0;
    highp float z = c.z - (0.5 + 1.0 * min(slope, 4.0)) * u_sun.z;
    highp float d = 0.75 * u_sun.y;
    // Four filtered taps: a soft edge about three texels wide. Lod, as receivers sample inside a branch
    float lit = textureLod(u_sun_shadow, vec3(c.xy + vec2(-d, -d), z), 0.0) +
                textureLod(u_sun_shadow, vec3(c.xy + vec2(d, -d), z), 0.0) +
                textureLod(u_sun_shadow, vec3(c.xy + vec2(-d, d), z), 0.0) +
                textureLod(u_sun_shadow, vec3(c.xy + vec2(d, d), z), 0.0);
    return u_sun.x * (1.0 - lit * 0.25) * (1.0 - smoothstep(0.9, 1.0, reach));
}

// How much the buildings round a point on the ground close it in, 0 to the occlusion's strength
float ground_occlusion(highp vec2 uv) {
    if (u_occlusion_ground.x <= 0.0) return 0.0;
    highp vec2 edge = abs(uv * 2.0 - 1.0);
    highp float reach = max(edge.x, edge.y);
    if (reach >= 1.0) return 0.0;
    float near = clamp(2.0 * textureLod(u_occlusion, uv, 0.0).r, 0.0, 1.0);
    return u_occlusion_ground.x * pow(near, u_occlusion_ground.y) * (1.0 - smoothstep(0.8, 1.0, reach));
}

// The lamplight at a point of the ground: rgb from lamps, at its strength, and a the share lit buildings spill
vec4 lamp_light(highp vec2 uv) {
    if (u_light.a <= 0.0) return vec4(0.0);
    highp vec2 edge = abs(uv * 2.0 - 1.0);
    highp float reach = max(edge.x, edge.y);
    if (reach >= 1.0) return vec4(0.0);
    vec4 light = textureLod(u_lights, uv, 0.0) * (1.0 - smoothstep(0.8, 1.0, reach));
    return vec4(light.rgb * u_light.a, light.a);
}

// What the shading lays on the ground at a point, premultiplied: the shadow's tint over all it covers, and the
// lamplight added over them
vec4 ground_shade(highp vec4 sun, highp vec2 occlusion_uv) {
    float shadow = sun_shade(sun, u_occlusion_ground.z) * u_occlusion_ground.w;
    float occlusion = ground_occlusion(occlusion_uv);
    vec4 light = lamp_light(occlusion_uv);
    return vec4(u_shadow_color.rgb * shadow + light.rgb + u_light.rgb * light.a,
                1.0 - (1.0 - shadow) * (1.0 - occlusion));
}


in highp vec3 v_color;
in highp vec3 v_base;
in highp vec3 v_lamp_base;
in highp vec3 v_light;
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

// The lamplight on the ground under a point, faded by its height over the ground (the web's `lampLight`, 6 m)
highp vec3 object_lamp_light(highp vec2 uv, highp float height) {
    if (u_light.a <= 0.0) return vec3(0.0);
    highp vec2 edge = abs(uv * 2.0 - 1.0);
    highp float reach = max(edge.x, edge.y);
    if (reach >= 1.0) return vec3(0.0);
    highp vec4 light = textureLod(u_lights, uv, 0.0);
    return (light.rgb * u_light.a + u_light.rgb * light.a) * (1.0 - smoothstep(0.8, 1.0, reach)) *
           exp(-max(height, 0.0) / 6.0);
}

void main() {
    if (v_leaf < 0.999) {
        highp float cover = u_color_alt.w > 0.0 ? hash3(vec3(floor(gl_FragCoord.xy), 0.0)) : clumps(v_grain);
        if (cover > v_leaf) discard;
    }
    // A face turned from the sun is in its own shadow; one turned to it in whatever stands between. Near edge-on
    // the map cannot tell which, so the two ease into each other.
    highp float facing = clamp(v_facing, 0.0, 1.0);
    highp float shadowed = sun_shade(v_sun, sqrt(1.0 - facing * facing) / max(facing, 0.2));
    highp float shade = u_sun.x > 0.0 ? mix(u_sun.x, shadowed, smoothstep(-0.3, 0.3, v_facing)) : 0.0;
    highp vec3 lit = v_color + v_lamp_base * object_lamp_light(v_light.xy, v_light.z);
    // A lamp is drawn lit at night
    lit = mix(lit, v_base, u_light.a > 0.0 ? u_crown.w : 0.0);
    highp vec3 color = mix(lit, u_shadow_color.rgb, u_occlusion_ground.w * shade);
    fragColor = vec4(color * u_flags.x, u_flags.x);
}
)";
};

} // namespace shaders
} // namespace mln
