layout (std140) uniform ObjectCastUBO {
    highp mat4 u_matrix;
};

void main() {
    fragColor = vec4(1.0);
}
