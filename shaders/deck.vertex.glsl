layout (std140) uniform DeckPropsUBO {
    highp vec4 u_palette[19];
    highp vec4 u_deck_light;
    highp vec4 u_view;
    highp vec4 u_params;
};

layout (std140) uniform DeckDrawableUBO {
    highp mat4 u_matrix;
    highp vec4 u_eye;
    highp vec4 u_flags;
    highp mat4 u_sun_light;
    highp mat4 u_occlusion_uv;
};

layout (location = 0) in vec3 a_position;
layout (location = 1) in vec4 a_normal;
layout (location = 2) in vec4 a_slots;
layout (location = 3) in float a_bias;
layout (location = 4) in vec3 a_spread;
layout (location = 5) in float a_lift;
layout (location = 6) in float a_along;

out vec4 v_color;
out highp vec4 v_sun;
out highp vec2 v_occlusion;
out highp float v_grade;
out highp float v_slope;

// A route slot behind the travelled distance takes the travelled one, two slots on.
int routeSlot(int slot, int shift) {
    return slot == 15 || slot == 16 ? slot + shift : slot;
}

void main() {
    bool lifted = u_flags.y > 0.5;
    float scale = u_params.y;
    vec3 light = u_deck_light.xyz;
    vec3 normal = a_normal.xyz / 127.0;
    vec3 n = normalize(vec3(normal.xy, lifted ? normal.z : normal.z / scale));
    float sun = dot(n, light) * 0.5 + 0.5;
    float sky = n.z * 0.5 + 0.5;
    float lit = mix(0.62, 1.0, mix(sun, sky, 0.6));
    // A route vertex carries its metres along the route; a baked part reads -1 travelled and never shifts.
    int shift = a_along >= 0.0 && a_along < u_flags.x ? 2 : 0;
    vec3 high = u_palette[routeSlot(int(a_slots.x), shift)].rgb;
    vec3 low = u_palette[routeSlot(int(a_slots.y), shift)].rgb;
    float slope = mix(1.0 - u_deck_light.w, 1.0, clamp(dot(n, light), 0.0, 1.0));
    float level = mix(1.0 - u_deck_light.w, 1.0, clamp(light.z, 0.0, 1.0));
    float relief = clamp(mix(1.0, slope / max(level, 0.05), u_params.z), 0.3, 1.5);
    vec3 color = mix(low, high, u_view.z) * mix(max(lit, n.z), relief, smoothstep(0.85, 0.95, n.z));
    v_color = vec4(color, u_params.w);

    vec3 p = vec3(a_position.xy, lifted ? a_position.z + (scale - 1.0) * a_lift : a_position.z * scale);
    // A painted line is widened to at least the minimum line width across on screen.
    if (a_spread.z > 0.0) {
        vec4 c0 = u_matrix * vec4(p, 1.0);
        vec4 c1 = u_matrix * vec4(p + vec3(a_spread.xy, 0.0), 1.0);
        float px = length((c1.xy / c1.w - c0.xy / c0.w) * u_view.xy * 0.5);
        p.xy += a_spread.xy * max(0.0, u_params.x * 0.5 / max(px, 1e-6) - a_spread.z);
    }
    v_sun = u_sun_light * vec4(p, 1.0);
    v_occlusion = (u_occlusion_uv * vec4(p, 1.0)).xy;
    // 1 where the surface lies on the ground, by the bias a vertex there has, to 0 clear of it
    v_grade = u_view.w > 0.0 ? clamp(a_bias / u_view.w, 0.0, 1.0) : 0.0;
    v_slope = sqrt(max(0.0, 1.0 - n.z * n.z)) / max(abs(n.z), 0.2);
    if (a_bias > 0.0) p += normalize(u_eye.xyz - p) * a_bias * u_eye.w;
    gl_Position = clip_z_bias(u_matrix * vec4(p, 1.0), u_flags.z);
    if (u_flags.w > 0.5) gl_Position.z = gl_Position.w;
}
