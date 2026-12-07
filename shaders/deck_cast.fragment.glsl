layout (std140) uniform DeckCastUBO {
    highp mat4 u_matrix;
    highp vec4 u_params;
};

void main() {
    fragColor = vec4(1.0);
}
