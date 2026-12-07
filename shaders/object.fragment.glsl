layout (std140) uniform ObjectPropsUBO {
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

#include "_shading.glsl"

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
    // A face turned from the sun is in its own shadow; one turned to it in whatever stands between. Near edge-on
    // the map cannot tell which, so the two ease into each other.
    highp float facing = clamp(v_facing, 0.0, 1.0);
    highp float shadowed = sun_shade(v_sun, sqrt(1.0 - facing * facing) / max(facing, 0.2));
    highp float shade = u_sun.x > 0.0 ? mix(u_sun.x, shadowed, smoothstep(-0.3, 0.3, v_facing)) : 0.0;
    highp vec3 color = mix(v_color, u_shadow_color.rgb, u_occlusion_ground.w * shade);
    fragColor = vec4(color * u_flags.x, u_flags.x);
}
