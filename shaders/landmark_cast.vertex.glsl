#include "_landmark_ubo.glsl"
#include "_landmark.glsl"

out highp vec2 v_uv;
out highp float v_above;

// The model where it stands, into the sun's depth or the overhead occlusion: no light; lamps cast nothing
void main() {
    int m = int(a_material);
    v_uv = a_uv;
    highp vec3 p = (u_node * vec4(a_position, 1.0)).xyz;
    highp vec3 q = landmark_local() * p;
    v_above = (p.y - landmark_ground_under(p.xz) - u_place.x) * u_place.z;
    gl_Position = u_matrix * vec4(q, 1.0);
    if (u_emissions[m].a == 2.0) gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
}
