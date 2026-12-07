#include "_landmark_ubo.glsl"

uniform sampler2D u_mask;

in highp vec2 v_uv;
in highp float v_above;

void main() {
    // The occlusion seeds the low slab of a model, as the buildings' footprints do
    if (u_draw.w > 0.5 && v_above < -0.5) discard;
    if (u_draw.y >= 0.0) {
        highp float a = texture(u_mask, v_uv).a;
        highp vec2 texels = v_uv * vec2(textureSize(u_mask, 0));
        highp vec2 d = max(abs(dFdx(texels)), abs(dFdy(texels)));
        a *= 1.0 + max(0.0, log2(max(d.x, d.y))) * 0.3;
        if (a < u_draw.y) discard;
    }
    fragColor = u_draw.w > 0.5 ? vec4(1.0 - smoothstep(6.0, 20.0, v_above)) : vec4(0.0);
}
