layout (std140) uniform VehiclePuckDrawableUBO {
    highp mat4 puck_matrix;
    highp vec4 puck_frame;
    highp vec4 puck_paint;
    highp vec4 puck_light;
    highp vec4 puck_size;
};

in highp vec3 v_color;
in highp vec2 v_uv;

void main() {
    if (puck_frame.w > 0.5) {
        highp float a = 0.34 * (1.0 - smoothstep(0.45, 1.0, length(v_uv)));
        fragColor = vec4(0.0, 0.0, 0.0, a);
        return;
    }
    fragColor = vec4(pow(v_color, vec3(1.0 / 2.2)), 1.0);
}
