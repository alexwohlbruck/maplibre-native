layout (std140) uniform LandmarkPropsUBO {
    highp vec4 u_style_light;
    highp vec4 u_flavor;
    highp vec4 u_foliage_alt;
};

#include "_landmark_ubo.glsl"
#include "_landmark.glsl"

out highp vec3 v_normal;
out highp vec2 v_uv;
out highp float v_floor;
out highp vec3 v_model;
out highp vec3 v_model_normal;
out highp vec4 v_sun;
out highp vec2 v_light_uv;
out highp vec3 v_anchor;
flat out highp vec3 v_color;
flat out highp vec3 v_emission;
flat out highp float v_role;
out highp float v_floodlight;
out highp float v_above;

void main() {
    int m = int(a_material);
    v_floodlight = a_floodlight;
    v_color = u_colors[m].rgb;
    v_emission = u_emissions[m].rgb;
    v_role = u_emissions[m].a;
    mat3 node = mat3(u_node);
    v_normal = landmark_turn() * (node * a_normal);
    v_uv = a_uv;
    highp vec3 p = (u_node * vec4(a_position, 1.0)).xyz;
    highp vec3 q = landmark_local() * p;
    v_floor = q.z - u_place.y;
    v_above = (p.y - landmark_ground_under(p.xz) - u_place.x) * u_place.z;
    v_model = vec3(p.x, p.z, p.y) * u_place.z;
    v_model_normal = node * a_normal;
    v_sun = u_sun_matrix * vec4(q, 1.0);
    v_light_uv = (u_light_uv * vec4(q, 1.0)).xy;
    v_anchor = q;
    gl_Position = u_matrix * vec4(q, 1.0);
    // A lamp is drawn lit, at night, or not at all
    if (v_role == 2.0 && u_flavor.w < 0.5) gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
}
