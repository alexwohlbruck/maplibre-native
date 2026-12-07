// The landmark layer's blocks (landmark_layer_ubo.hpp), shared by the draw and cast programs
layout (std140) uniform LandmarkDrawableUBO {
    highp mat4 u_matrix;
    highp mat4 u_sun_matrix;
    highp mat4 u_light_uv;
    highp mat4 u_node;
    highp vec4 u_local[3];
    highp vec4 u_turn[3];
    highp vec4 u_bounds;
    highp vec4 u_eye;
    highp vec4 u_ground[13];
    highp vec4 u_place;
    highp vec4 u_look;
    highp vec4 u_palette;
    highp vec4 u_draw;
    highp vec4 u_colors[16];
    highp vec4 u_emissions[16];
};
