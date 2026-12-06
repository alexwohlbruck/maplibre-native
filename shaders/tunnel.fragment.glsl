layout (std140) uniform TunnelDrawableUBO {
    highp mat4 u_matrix;
    highp vec4 u_light;
};

in vec3 v_color;

void main() {
    fragColor = vec4(v_color, 1.0);
}
