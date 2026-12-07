layout (std140) uniform LandmarkGlowUBO {
    highp mat4 u_matrix;
    highp vec4 u_local[3];
    highp vec4 u_glow;
    highp vec4 u_params;
};

in highp vec2 v_at;
flat in highp vec2 v_half;
flat in highp float v_margin;
flat in highp vec4 v_glow;
flat in highp float v_disc;

void main() {
    highp float d = u_params.x < 0.5 ? length(v_at)
        : v_disc > 0.5 ? max(length(v_at) - v_half.x, 0.0) : length(max(abs(v_at) - v_half, 0.0));
    highp float fall = 1.0 - clamp(d / v_margin, 0.0, 1.0);
    highp float a = v_glow.a * fall * fall;
    // Added onto what is behind it
    fragColor = vec4(v_glow.rgb * a, 0.0);
}
