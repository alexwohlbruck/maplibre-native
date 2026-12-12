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
    highp vec4 u_tunnel_light;
    highp mat4 u_sun_light;
};

layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec3 a_normal;
layout(location = 2) in vec3 a_color;

out vec3 v_color;
out highp vec4 v_sun;
out highp float v_slope;

void main() {
    vec3 n = normalize(a_normal);
    float sun = dot(n, u_tunnel_light.xyz) * 0.5 + 0.5;
    float sky = n.z * 0.5 + 0.5;
    float lit = mix(0.62, 1.0, mix(sun, sky, 0.6));
    v_color = a_color * mix(max(lit, n.z), 1.0, smoothstep(0.85, 0.95, n.z));
    v_sun = u_sun_light * vec4(a_pos, 1.0);
    v_slope = sqrt(max(0.0, 1.0 - n.z * n.z)) / max(abs(n.z), 0.2);
    gl_Position = u_matrix * vec4(a_pos, 1.0);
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


layout (std140) uniform TunnelDrawableUBO {
    highp mat4 u_matrix;
    highp vec4 u_tunnel_light;
    highp mat4 u_sun_light;
};

in vec3 v_color;
in highp vec4 v_sun;
in highp float v_slope;

// In the sun's shadow a wall takes the tint the ground beside it does, as the decks do
void main() {
    float shadow = u_occlusion_ground.w * sun_shade(v_sun, v_slope);
    fragColor = vec4(v_color * (1.0 - shadow) + u_shadow_color.rgb * shadow, 1.0);
}
)";
};

} // namespace shaders
} // namespace mln
