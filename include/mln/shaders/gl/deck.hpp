// Generated code, do not modify this file!
#pragma once
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::DeckShader, gfx::Backend::Type::OpenGL> {
    static constexpr const char* name = "DeckShader";
    static constexpr const char* vertex = R"(layout (std140) uniform DeckPropsUBO {
    highp vec4 u_palette[19];
    highp vec4 u_deck_light;
    highp vec4 u_view;
    highp vec4 u_params;
};

layout (std140) uniform DeckDrawableUBO {
    highp mat4 u_matrix;
    highp vec4 u_eye;
    highp vec4 u_flags;
    highp mat4 u_sun_light;
    highp mat4 u_occlusion_uv;
};

layout (location = 0) in vec3 a_position;
layout (location = 1) in vec4 a_normal;
layout (location = 2) in vec4 a_slots;
layout (location = 3) in float a_bias;
layout (location = 4) in vec3 a_spread;
layout (location = 5) in float a_lift;
layout (location = 6) in float a_along;

out vec4 v_color;
out highp vec4 v_sun;
out highp vec2 v_occlusion;
out highp float v_grade;
out highp float v_slope;

// A route slot behind the travelled distance takes the travelled one, two slots on.
int routeSlot(int slot, int shift) {
    return slot == 15 || slot == 16 ? slot + shift : slot;
}

void main() {
    bool lifted = u_flags.y > 0.5;
    float scale = u_params.y;
    vec3 light = u_deck_light.xyz;
    vec3 normal = a_normal.xyz / 127.0;
    vec3 n = normalize(vec3(normal.xy, lifted ? normal.z : normal.z / scale));
    float sun = dot(n, light) * 0.5 + 0.5;
    float sky = n.z * 0.5 + 0.5;
    float lit = mix(0.62, 1.0, mix(sun, sky, 0.6));
    // A route vertex carries its metres along the route; a baked part reads -1 travelled and never shifts.
    int shift = a_along >= 0.0 && a_along < u_flags.x ? 2 : 0;
    vec3 high = u_palette[routeSlot(int(a_slots.x), shift)].rgb;
    vec3 low = u_palette[routeSlot(int(a_slots.y), shift)].rgb;
    float slope = mix(1.0 - u_deck_light.w, 1.0, clamp(dot(n, light), 0.0, 1.0));
    float level = mix(1.0 - u_deck_light.w, 1.0, clamp(light.z, 0.0, 1.0));
    float relief = clamp(mix(1.0, slope / max(level, 0.05), u_params.z), 0.3, 1.5);
    vec3 color = mix(low, high, u_view.z) * mix(max(lit, n.z), relief, smoothstep(0.85, 0.95, n.z));
    v_color = vec4(color, u_params.w);

    vec3 p = vec3(a_position.xy, lifted ? a_position.z + (scale - 1.0) * a_lift : a_position.z * scale);
    // A painted line is widened to at least the minimum line width across on screen.
    if (a_spread.z > 0.0) {
        vec4 c0 = u_matrix * vec4(p, 1.0);
        vec4 c1 = u_matrix * vec4(p + vec3(a_spread.xy, 0.0), 1.0);
        float px = length((c1.xy / c1.w - c0.xy / c0.w) * u_view.xy * 0.5);
        p.xy += a_spread.xy * max(0.0, u_params.x * 0.5 / max(px, 1e-6) - a_spread.z);
    }
    v_sun = u_sun_light * vec4(p, 1.0);
    v_occlusion = (u_occlusion_uv * vec4(p, 1.0)).xy;
    // 1 where the surface lies on the ground, by the bias a vertex there has, to 0 clear of it
    v_grade = u_view.w > 0.0 ? clamp(a_bias / u_view.w, 0.0, 1.0) : 0.0;
    v_slope = sqrt(max(0.0, 1.0 - n.z * n.z)) / max(abs(n.z), 0.2);
    if (a_bias > 0.0) p += normalize(u_eye.xyz - p) * a_bias * u_eye.w;
    gl_Position = clip_z_bias(u_matrix * vec4(p, 1.0), u_flags.z);
    if (u_flags.w > 0.5) gl_Position.z = gl_Position.w;
}
)";
    static constexpr const char* fragment = R"(// The map's shading (RenderShading), read alike by every receiver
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


in vec4 v_color;
in highp vec4 v_sun;
in highp vec2 v_occlusion;
in highp float v_grade;
in highp float v_slope;

// In the sun's shadow a deck takes the tint the ground beside it does, and lying on the ground, its occlusion
void main() {
    float shadow = u_occlusion_ground.w * sun_shade(v_sun, v_slope);
    float occlusion = v_grade > 0.0 ? v_grade * ground_occlusion(v_occlusion) : 0.0;
    vec3 color = v_color.rgb * (1.0 - shadow) * (1.0 - occlusion) + u_shadow_color.rgb * shadow;
    fragColor = vec4(color * v_color.a, v_color.a);
}
)";
};

} // namespace shaders
} // namespace mln
