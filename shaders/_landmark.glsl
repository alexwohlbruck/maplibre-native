// The landmark vertex transform (the web's DRAW_VS): model space through the moving node, the axis swap, bearing and
// scale into the anchor's metres (east, south, up), and the ground under the model on its 7 x 7 grid.
layout (location = 0) in vec3 a_position;
layout (location = 1) in vec3 a_normal;
layout (location = 2) in vec2 a_uv;
layout (location = 3) in float a_material;
layout (location = 4) in float a_floodlight;

mat3 landmark_local() {
    return mat3(u_local[0].xyz, u_local[1].xyz, u_local[2].xyz);
}

mat3 landmark_turn() {
    return mat3(u_turn[0].xyz, u_turn[1].xyz, u_turn[2].xyz);
}

highp float landmark_ground_at(int i, int j) {
    int k = j * 7 + i;
    return u_ground[k / 4][k - (k / 4) * 4];
}

// The ground at a plan point, held at the grid's edge beyond it
highp float landmark_ground_under(highp vec2 xz) {
    highp vec2 span = max(u_bounds.zw - u_bounds.xy, vec2(1e-3));
    highp vec2 g = clamp((xz - u_bounds.xy) / span, 0.0, 1.0) * 6.0;
    ivec2 c = min(ivec2(floor(g)), ivec2(5));
    highp vec2 f = g - vec2(c);
    return mix(mix(landmark_ground_at(c.x, c.y), landmark_ground_at(c.x + 1, c.y), f.x),
               mix(landmark_ground_at(c.x, c.y + 1), landmark_ground_at(c.x + 1, c.y + 1), f.x),
               f.y);
}
