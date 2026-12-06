// An extrusion as the map's shading sees it, from the sun or from overhead: where it stands, and nothing else
layout (location = 0) in vec2 a_pos;
layout (location = 1) in vec2 a_decimals_ed;
layout (location = 2) in vec2 a_centroid;

layout (std140) uniform ShadingCastDrawableUBO {
    highp mat4 u_matrix;
    highp vec4 u_dem_coords;
    highp vec4 u_dem_unpack;
    highp float u_dem_dim;
    highp float u_dem_exaggeration;
    highp float u_dem_enabled;
    highp float u_lit;
    highp float u_base_t;
    highp float u_height_t;
    highp float u_facade_style_t;
    highp float u_facade_seed_t;
    highp float u_base;
    highp float u_height;
    highp float u_facade_style;
    highp float u_facade_seed;
};

uniform sampler2D u_dem;

// The building's style, its seed as the shaded walls hash it, and its height
out highp vec3 v_lit;

float shade_hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

#pragma mapbox: define highp float base
#pragma mapbox: define highp float height
#pragma mapbox: define highp float facade_style
#pragma mapbox: define highp float facade_seed

void main() {
    #pragma mapbox: initialize highp float base
    #pragma mapbox: initialize highp float height
    #pragma mapbox: initialize highp float facade_style
    #pragma mapbox: initialize highp float facade_seed

    v_lit = vec3(facade_style, shade_hash(vec2(mod(facade_seed, 256.0), floor(facade_seed / 256.0)) + 0.5), max(0.0, height));
    if (height < 0.0) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        return;
    }

    // Raised by the terrain as the extrusion is drawn (fill_extrusion.vertex.glsl)
    base = max(0.0, base);
    height = max(0.0, height);
    float ele = get_elevation(a_centroid, u_dem, u_dem_coords, u_dem_unpack, u_dem_dim, u_dem_exaggeration, u_dem_enabled);
    base += ele - (base > 0.0 ? 0.0 : 10.0) * u_dem_enabled;
    height += ele;

    float top = mod(a_decimals_ed.x, 2.0);
    vec2 decimals = unpack_float(floor(a_decimals_ed.x / 2.0)) / 128.0;
    gl_Position = u_matrix * vec4(a_pos + decimals, top > 0.0 ? height : base, 1.0);
}
