in highp vec4 v_sun;
in highp vec2 v_occlusion;

#include "_shading.glsl"

void main() {
    fragColor = ground_shade(v_sun, v_occlusion);
}
