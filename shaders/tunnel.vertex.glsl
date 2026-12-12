layout (std140) uniform TunnelDrawableUBO {
    highp mat4 u_matrix;
    highp vec4 u_tunnel_light;
    highp mat4 u_sun_light;
};

layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec3 a_normal;
layout(location = 2) in vec3 a_color;

out vec3 v_color;
out highp vec4 v_sun;
out highp float v_slope;

void main() {
    vec3 n = normalize(a_normal);
    float sun = dot(n, u_tunnel_light.xyz) * 0.5 + 0.5;
    float sky = n.z * 0.5 + 0.5;
    float lit = mix(0.62, 1.0, mix(sun, sky, 0.6));
    v_color = a_color * mix(max(lit, n.z), 1.0, smoothstep(0.85, 0.95, n.z));
    v_sun = u_sun_light * vec4(a_pos, 1.0);
    v_slope = sqrt(max(0.0, 1.0 - n.z * n.z)) / max(abs(n.z), 0.2);
    gl_Position = u_matrix * vec4(a_pos, 1.0);
}
