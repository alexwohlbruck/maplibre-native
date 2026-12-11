layout (std140) uniform Mesh3DDrawableUBO {
    highp mat4 mesh_matrix;
    highp vec4 mesh_color;
    highp vec4 mesh_params;
};

uniform sampler2D u_image;

in highp vec2 v_uv;

// Unlit: the photogrammetry carries its light
void main() {
    fragColor = vec4(texture(u_image, v_uv).rgb * mesh_color.rgb, 1.0);
}
