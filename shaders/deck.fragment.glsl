#include "_shading.glsl"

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
