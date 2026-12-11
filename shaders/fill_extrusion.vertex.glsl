layout (location = 0) in vec2 a_pos;
layout (location = 1) in vec2 a_decimals_ed;
layout (location = 2) in vec2 a_normal2d;
// The lowest and highest ground under the polygon (fill_extrusion::anchorElevation)
layout (location = 3) in vec2 a_anchor_elevation;
out vec4 v_color;

layout (std140) uniform GlobalPaintParamsUBO {
    highp vec2 u_pattern_atlas_texsize;
    highp vec2 u_units_to_pixels;
    highp vec2 u_world_size;
    highp float u_camera_to_center_distance;
    highp float u_symbol_fade_change;
    highp float u_aspect_ratio;
    highp float u_pixel_ratio;
    highp float u_map_zoom;
    lowp float global_pad1;
};

layout (std140) uniform FillExtrusionDrawableUBO {
    highp mat4 u_matrix;
    highp vec2 u_pixel_coord_upper;
    highp vec2 u_pixel_coord_lower;
    highp float u_height_factor;
    highp float u_tile_ratio;
    // Interpolations
    highp float u_base_t;
    highp float u_height_t;
    highp float u_color_t;
    highp float u_pattern_from_t;
    highp float u_pattern_to_t;
    lowp float drawable_pad1;
    // 3D terrain elevation
    highp vec4 u_dem_coords;
    highp vec4 u_dem_unpack;
    highp float u_dem_dim;
    highp float u_dem_exaggeration;
    lowp float u_dem_enabled;
    lowp float drawable_pad2;
    // The shading: its interpolations, the sun's view and the ground's texture from the tile, and the z14 grid walls are measured on
    highp float u_roof_color_t;
    highp float u_facade_style_t;
    highp float u_facade_seed_t;
    lowp float drawable_pad3;
    highp mat4 u_sun_matrix;
    highp mat4 u_occlusion_matrix;
    highp vec2 u_wall_origin;
    highp float u_unit_metres;
    lowp float drawable_pad4;
};

uniform sampler2D u_dem;

layout (std140) uniform FillExtrusionTilePropsUBO {
    highp vec4 u_pattern_from;
    highp vec4 u_pattern_to;
    highp vec2 u_texsize;
    lowp float tileprops_pad1;
    lowp float tileprops_pad2;
};

layout (std140) uniform FillExtrusionPropsUBO {
    highp vec4 u_color;
    highp vec3 u_lightcolor;
    lowp float props_pad1;
    highp vec3 u_lightpos;
    highp float u_base;
    highp float u_height;
    highp float u_lightintensity;
    highp float u_vertical_gradient;
    highp float u_opacity;
    highp float u_fade;
    highp float u_from_scale;
    highp float u_to_scale;
    lowp float props_pad2;
    highp vec4 u_roof_color;
    highp float u_facade_style;
    highp float u_facade_seed;
    lowp float props_pad3;
    lowp float props_pad4;
};

#include "_shading_ubo.glsl"

out vec3 v_ambient;
out float v_facing;
out highp vec4 v_sun;
out float v_dark;
// Height up the wall (below 0 on a roof), the roofline edge's width in the same units, and how much of it shows
out vec3 v_edge;
// Metres along the wall, metres up it, and the roof's height (0 on a roof)
out highp vec3 v_wall;
out highp vec2 v_facade;
out highp vec2 v_light;

float shade_hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

#pragma mapbox: define highp float base
#pragma mapbox: define highp float height
#pragma mapbox: define highp vec4 color
#pragma mapbox: define highp vec4 roof_color
#pragma mapbox: define highp float facade_style
#pragma mapbox: define highp float facade_seed

void main() {
    #pragma mapbox: initialize highp float base
    #pragma mapbox: initialize highp float height
    #pragma mapbox: initialize highp vec4 color
    #pragma mapbox: initialize highp vec4 roof_color
    #pragma mapbox: initialize highp float facade_style
    #pragma mapbox: initialize highp float facade_seed

    // A negative height hides the feature: every vertex lands outside clip space
    if (height < 0.0) {
        gl_Position = vec4(-2.0, -2.0, -2.0, 1.0);
        return;
    }

    vec3 normal = vec3(a_normal2d / 16384.0, a_normal2d.x == 0.0 && a_normal2d.y == 0.0 ? 1.0 : 0.0);

    // The shading measures the structure itself, before the terrain raises it
    float gradient_base = max(0.0, base);
    float gradient_height = max(0.0, height);

    // On the lowest ground under the polygon, ground-level floors in a 10 m basement, and a grounded roof clear of the
    // highest ground under it
    vec2 ground = a_anchor_elevation * u_dem_enabled;
    bool grounded = base <= 0.0;
    base = max(0.0, base) + ground.x - (grounded ? 10.0 : 0.0) * u_dem_enabled;
    height = max(0.0, height) + ground.x;
    if (grounded && u_dem_enabled > 0.0) height = max(height, ground.y + GROUND_CLEARANCE);

    float t = mod(a_decimals_ed.x, 2.0);
    float z = t > 0.0 ? height : base;
    vec2 decimals = unpack_float(floor(a_decimals_ed.x / 2.0)) / 128.0;
    vec2 pos = a_pos + decimals;

#ifdef PROJECTION_GLOBE
    // The shading is Mercator only; on the globe it stands aside (RenderShading). GL ES links a program only when the
    // vertex stage writes every input the fragment stage reads.
    gl_Position = projectTileFor3D(pos, z);
    v_ambient = vec3(0.0);
    v_facing = 0.0;
    v_sun = vec4(0.0);
    v_dark = 0.0;
    v_edge = vec3(0.0);
    v_wall = vec3(0.0);
    v_facade = vec2(0.0);
    v_light = vec2(0.0);
#else
    gl_Position = u_matrix * vec4(pos, z, 1);

    if (u_shade_flags.x > 0.0) {
        bool wall = normal.z == 0.0;
        float wall_ratio = wall ? t : -1.0;
        vec2 tangent = normalize(vec2(-normal.y, normal.x) + 1e-6);
        v_wall = vec3(dot(pos + u_wall_origin, tangent) * u_unit_metres, t > 0.0 ? gradient_height : gradient_base, wall ? gradient_height : 0.0);
        v_facade = vec2(facade_style, shade_hash(vec2(mod(facade_seed, 256.0), floor(facade_seed / 256.0)) + 0.5));

        // exp(-3) = 0.0498, 1 / (1 - exp(-3)) = 1.0524
        float band = u_shade.y;
        float dark = (wall_ratio < 0.0 || wall_ratio >= band) ? 0.0 : (exp(-3.0 * wall_ratio / band) - 0.0498) * 1.0524;
        v_dark = u_shade.x * dark;

        // The roofline edge is a width in pixels: the wall's top and foot differ from this vertex only in height,
        // which the matrix's third column carries
        vec4 top = gl_Position + (height - z) * u_matrix[2];
        vec4 foot = gl_Position + (base - z) * u_matrix[2];
        float wall_px = (top.w > 0.001 && foot.w > 0.001) ? length((top.xy / top.w - foot.xy / foot.w) * abs(u_units_to_pixels) * u_pixel_ratio) : 0.0;
        v_edge = vec3(wall_ratio, min(u_shade.w / max(wall_px, 1.0), 0.25), smoothstep(1.5, 4.0, wall_px / max(u_shade.w, 0.001)));

        vec4 surface = (!wall && roof_color.a > 0.0) ? roof_color : color;
        float luminance = dot(surface.rgb, vec3(0.2126, 0.7152, 0.0722));
        surface.rgb += vec3(0.03);
        float directional = clamp(dot(normal, u_lightpos), 0.0, 1.0);
        directional = mix(1.0 - u_lightintensity, max(1.0 - luminance + u_lightintensity, 1.0), directional);
        v_facing = dot(normal, normalize(u_lightpos));
        float rise = wall ? mix(1.0 - u_sun_tint.w, 1.0, sqrt(wall_ratio)) : 1.0 + u_sky_tint.w;
        v_color = vec4(clamp(surface.rgb * directional * mix(u_sky_tint.rgb, u_sun_tint.rgb, clamp(v_facing, 0.0, 1.0)) * rise, 0.0, 1.0), u_opacity);
        v_ambient = clamp(surface.rgb * (1.0 - u_lightintensity) * u_sky_tint.rgb * rise, 0.0, 1.0);
        v_sun = u_sun_matrix * vec4(pos, z, 1.0);
        v_light = (u_occlusion_matrix * vec4(pos, 0.0, 1.0)).xy;
        return;
    }
#endif

    // Relative luminance (how dark/bright is the surface color?)
    float colorvalue = color.r * 0.2126 + color.g * 0.7152 + color.b * 0.0722;

    v_color = vec4(0.0, 0.0, 0.0, 1.0);

    // Add slight ambient lighting so no extrusions are totally black
    vec4 ambientlight = vec4(0.03, 0.03, 0.03, 1.0);
    color += ambientlight;

    // Calculate cos(theta), where theta is the angle between surface normal and diffuse light ray
    float directional = clamp(dot(normal, u_lightpos), 0.0, 1.0);

    // Adjust directional so that
    // the range of values for highlight/shading is narrower
    // with lower light intensity
    // and with lighter/brighter surface colors
    directional = mix((1.0 - u_lightintensity), max((1.0 - colorvalue + u_lightintensity), 1.0), directional);

    // Add gradient along z axis of side surfaces
    if (normal.z == 0.0) {
        // This avoids another branching statement, but multiplies by a constant of 0.84 if no vertical gradient,
        // and otherwise calculates the gradient based on base + height
        float fMin = mix(0.7, 0.98, 1.0 - u_lightintensity);
        float factor = clamp((t + base) * pow(height / 150.0, 0.5), fMin, 1.0);
        directional *= (1.0 - u_vertical_gradient) + (u_vertical_gradient * factor);
    }

    // Assign final color based on surface + ambient light color, diffuse light directional, and light color
    // with lower bounds adjusted to hue of light
    // so that shading is tinted with the complementary (opposite) color to the light color
    v_color.r += clamp(color.r * directional * u_lightcolor.r, mix(0.0, 0.3, 1.0 - u_lightcolor.r), 1.0);
    v_color.g += clamp(color.g * directional * u_lightcolor.g, mix(0.0, 0.3, 1.0 - u_lightcolor.g), 1.0);
    v_color.b += clamp(color.b * directional * u_lightcolor.b, mix(0.0, 0.3, 1.0 - u_lightcolor.b), 1.0);
    v_color *= u_opacity;
}
