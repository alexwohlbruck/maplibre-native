layout (std140) uniform LightPoolUBO {
    highp mat4 u_matrix;
    highp vec4 u_local[3];
    highp vec4 u_params;
};

in highp vec2 v_corner;
in highp vec3 v_color;

void main() {
    highp float fall = 1.0 - clamp(length(v_corner), 0.0, 1.0);
    fragColor = vec4(v_color * fall * fall, 0.0);
}
