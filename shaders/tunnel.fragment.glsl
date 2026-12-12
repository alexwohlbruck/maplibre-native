#include "_shading.glsl"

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
