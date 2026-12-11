layout (std140) uniform Mesh3DDrawableUBO {
    highp mat4 mesh_matrix;
    highp vec4 mesh_color;
    highp vec4 mesh_params;
};

layout (location = 0) in vec3 a_position;
layout (location = 1) in vec2 a_uv;

out highp vec2 v_uv;

// A 3D tile's mesh in its anchor's metres; or, with mesh_params.x set, a quad over the screen that resets the depth
void main() {
    v_uv = a_uv;
    gl_Position = mesh_params.x > 0.5 ? vec4(a_position.xy, 0.0, 1.0) : mesh_matrix * vec4(a_position, 1.0);
}
