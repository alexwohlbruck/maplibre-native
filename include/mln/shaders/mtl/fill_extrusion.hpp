#pragma once

#include <mln/shaders/fill_extrusion_layer_ubo.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/mtl/shader_program.hpp>
#include <mln/shaders/mtl/shading.hpp>

namespace mln {
namespace shaders {

constexpr auto fillExtrusionShaderPrelude = MLN_SHADING_MSL_PRELUDE R"(

enum {
    idFillExtrusionDrawableUBO = idDrawableReservedVertexOnlyUBO,
    idFillExtrusionTilePropsUBO = drawableReservedUBOCount,
    idFillExtrusionPropsUBO,
    idFillExtrusionShadingUBO,
    fillExtrusionUBOCount
};

struct alignas(16) FillExtrusionDrawableUBO {
    /*   0 */ float4x4 matrix;
    /*  64 */ float2 pixel_coord_upper;
    /*  72 */ float2 pixel_coord_lower;
    /*  80 */ float height_factor;
    /*  84 */ float tile_ratio;

    // Interpolations
    /*  88 */ float base_t;
    /*  92 */ float height_t;
    /*  96 */ float color_t;
    /* 100 */ float pattern_from_t;
    /* 104 */ float pattern_to_t;
    /* 108 */ float pad1;

    // 3D terrain elevation
    /* 112 */ float4 dem_coords;
    /* 128 */ float4 dem_unpack;
    /* 144 */ float dem_dim;
    /* 148 */ float dem_exaggeration;
    /* 152 */ float dem_enabled;
    /* 156 */ float pad2;

    // The shading
    /* 160 */ float roof_color_t;
    /* 164 */ float facade_style_t;
    /* 168 */ float facade_seed_t;
    /* 172 */ float pad3;
    /* 176 */ float4x4 sun_matrix;
    /* 240 */ float4x4 occlusion_matrix;
    /* 304 */ float2 wall_origin;
    /* 312 */ float unit_metres;
    /* 316 */ float pad4;
    /* 320 */
};
static_assert(sizeof(FillExtrusionDrawableUBO) == 20 * 16, "wrong size");

struct alignas(16) FillExtrusionTilePropsUBO {
    /*  0 */ float4 pattern_from;
    /* 16 */ float4 pattern_to;
    /* 32 */ float2 texsize;
    /* 40 */ float pad1;
    /* 44 */ float pad2;
    /* 48 */
};
static_assert(sizeof(FillExtrusionTilePropsUBO) == 3 * 16, "wrong size");

/// Evaluated properties that do not depend on the tile
struct alignas(16) FillExtrusionPropsUBO {
    /*  0 */ float4 color;
    /* 16 */ float4 light_color_pad;
    /* 32 */ float4 light_position_base;
    /* 48 */ float height;
    /* 52 */ float light_intensity;
    /* 56 */ float vertical_gradient;
    /* 60 */ float opacity;
    /* 64 */ float fade;
    /* 68 */ float from_scale;
    /* 72 */ float to_scale;
    /* 76 */ float pad2;
    /* 80 */ float4 roof_color;
    /* 96 */ float facade_style;
    /* 100 */ float facade_seed;
    /* 104 */ float pad3;
    /* 108 */ float pad4;
    /* 112 */
};
static_assert(sizeof(FillExtrusionPropsUBO) == 7 * 16, "wrong size");

// What a shaded extrusion's vertex hands its fragment (the shading's SHADING branch)
struct ShadedStage {
    float4 color;
    float3 ambient;
    float facing;
    float4 sun;
    float dark;
    float3 edge;
    float3 wall;
    float2 facade;
    float2 light;
};

// A shaded vertex: `pos` in tile units, `t` 1 at the top, `z` its drawn height and `base`/`height` the drawn foot and
// top, all after the terrain lifted them; `gradient_base`/`gradient_height` the structure's own
inline ShadedStage shade_extrusion(float2 pos, float3 normal, float t, float z, float base, float height,
                                   float gradient_base, float gradient_height, float4 position, float4 color,
                                   float4 roof_color, float facade_style, float facade_seed,
                                   device const FillExtrusionDrawableUBO& drawable,
                                   device const FillExtrusionPropsUBO& props, device const ShadingUBO& shading,
                                   device const GlobalPaintParamsUBO& paint) {
    ShadedStage out;
    const bool wall = normal.z == 0.0;
    const float wall_ratio = wall ? t : -1.0;
    const float2 tangent = normalize(float2(-normal.y, normal.x) + 1e-6);
    out.wall = float3(dot(pos + drawable.wall_origin, tangent) * drawable.unit_metres,
                      t > 0.0 ? gradient_height : gradient_base, wall ? gradient_height : 0.0);
    out.facade = float2(facade_style, shade_hash(float2(glMod(facade_seed, 256.0), floor(facade_seed / 256.0)) + 0.5));

    // exp(-3) = 0.0498, 1 / (1 - exp(-3)) = 1.0524
    const float band = shading.shade.y;
    const float dark = (wall_ratio < 0.0 || wall_ratio >= band) ? 0.0 : (exp(-3.0 * wall_ratio / band) - 0.0498) * 1.0524;
    out.dark = shading.shade.x * dark;

    // The roofline edge is a width in pixels: the wall's top and foot differ from this vertex only in height, which
    // the matrix's third column carries
    const float4 top = position + (height - z) * drawable.matrix[2];
    const float4 foot = position + (base - z) * drawable.matrix[2];
    const float wall_px = (top.w > 0.001 && foot.w > 0.001)
                              ? length((top.xy / top.w - foot.xy / foot.w) * abs(paint.units_to_pixels) * paint.pixel_ratio)
                              : 0.0;
    out.edge = float3(wall_ratio, min(shading.shade.w / max(wall_px, 1.0), 0.25),
                      smoothstep(1.5, 4.0, wall_px / max(shading.shade.w, 0.001)));

    float4 surface = (!wall && roof_color.a > 0.0) ? roof_color : color;
    const float luminance = dot(surface.rgb, float3(0.2126, 0.7152, 0.0722));
    surface.rgb += float3(0.03);
    const float3 lightpos = props.light_position_base.xyz;
    float directional = clamp(dot(normal, lightpos), 0.0, 1.0);
    directional = mix(1.0 - props.light_intensity, max(1.0 - luminance + props.light_intensity, 1.0), directional);
    out.facing = dot(normal, normalize(lightpos));
    const float rise = wall ? mix(1.0 - shading.sun_tint.w, 1.0, sqrt(wall_ratio)) : 1.0 + shading.sky_tint.w;
    out.color = float4(clamp(surface.rgb * directional * mix(shading.sky_tint.rgb, shading.sun_tint.rgb,
                                                              clamp(out.facing, 0.0, 1.0)) * rise, 0.0, 1.0),
                       props.opacity);
    out.ambient = clamp(surface.rgb * (1.0 - props.light_intensity) * shading.sky_tint.rgb * rise, 0.0, 1.0);
    out.sun = drawable.sun_matrix * float4(pos, z, 1.0);
    out.light = (drawable.occlusion_matrix * float4(pos, 0.0, 1.0)).xy;
    return out;
}

// A shaded fragment, premultiplied
inline half4 shade_extrusion_fragment(float4 v_color, float3 v_ambient, float v_facing, float4 v_sun, float v_dark,
                                      float3 v_edge, float3 v_wall, float2 v_facade, float2 v_light,
                                      device const ShadingUBO& shading,
                                      depth2d<float, access::sample> sunMap, sampler sunSampler,
                                      texture2d<float, access::sample> lightsMap, sampler lightsSampler) {
    const float edge = v_edge.x < 0.0 ? 0.0 : v_edge.z * (1.0 - smoothstep(0.0, v_edge.y, 1.0 - v_edge.x));
    // A face in another's shadow takes the light of a face turned from the sun
    const float facing = clamp(v_facing, 0.0, 1.0);
    const float shade = facing > 0.0 ? sun_shade(v_sun, sqrt(1.0 - facing * facing) / max(facing, 0.2), shading, sunMap, sunSampler) : 0.0;
    float3 color = mix(v_color.rgb, v_ambient * 0.9, shade) * (1.0 - v_dark);
    if (shading.shade_flags.y > 0.0 && v_wall.z > 0.0) color = shade_wall(color, v_wall, v_facade.y, v_facade.x, shading);
    color *= 1.0 - shading.shade.z * edge;
    // Lamplight reaches a wall near the ground, in the wall's own colour
    color += (color + 0.12) * lamp_light(v_light, shading, lightsMap, lightsSampler).rgb *
             exp(-max(v_wall.y, 0.0) / shading.shade_flags.z);
    return half4(float4(color * v_color.a, v_color.a));
}

)";

template <>
struct ShaderSource<BuiltIn::FillExtrusionShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "FillExtrusionShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 9> attributes;
    static constexpr std::array<AttributeInfo, 0> instanceAttributes{};
    static const std::array<TextureInfo, 4> textures;

    static constexpr auto prelude = fillExtrusionShaderPrelude;
    static constexpr auto source = R"(

struct VertexStage {
    short2 pos [[attribute(0)]];
    ushort2 decimals_ed [[attribute(1)]];

#if !defined(HAS_UNIFORM_u_color)
    float4 color [[attribute(2)]];
#endif
#if !defined(HAS_UNIFORM_u_base)
    float2 base [[attribute(3)]];
#endif
#if !defined(HAS_UNIFORM_u_height)
    float2 height [[attribute(4)]];
#endif

    // Polygon centroid, for the terrain elevation lookup
    short2 centroid [[attribute(5)]];

#if !defined(HAS_UNIFORM_u_roof_color)
    float4 roof_color [[attribute(6)]];
#endif
#if !defined(HAS_UNIFORM_u_facade_style)
    float2 facade_style [[attribute(7)]];
#endif
#if !defined(HAS_UNIFORM_u_facade_seed)
    float2 facade_seed [[attribute(8)]];
#endif
};

struct FragmentStage {
    float4 position [[position, invariant]];
    half4 color;
    // The shading's
    float4 shaded_color;
    float3 ambient;
    float facing;
    float4 sun;
    float dark;
    float3 edge;
    float3 wall;
    float2 facade;
    float2 light;
};

struct FragmentOutput {
    half4 color [[color(0)]];
    //float depth [[depth(less)]]; // Write depth value if it's less than what's already there
};

FragmentStage vertex vertexMain(thread const VertexStage vertx [[stage_in]],
                                device const uint32_t& uboIndex [[buffer(idGlobalUBOIndex)]],
                                device const FillExtrusionDrawableUBO* drawableVector [[buffer(idFillExtrusionDrawableUBO)]],
                                device const FillExtrusionPropsUBO& props [[buffer(idFillExtrusionPropsUBO)]],
                                device const ShadingUBO& shading [[buffer(idFillExtrusionShadingUBO)]],
                                device const GlobalPaintParamsUBO& paintParams [[buffer(idGlobalPaintParamsUBO)]],
                                texture2d<float, access::sample> demTexture [[texture(0)]],
                                sampler demSampler [[sampler(0)]],
                                device const ProjectionUBO* projectionVector [[buffer(idProjectionUBO)]]) {

    device const FillExtrusionDrawableUBO& drawable = drawableVector[uboIndex];

#if defined(HAS_UNIFORM_u_base)
    auto base   = props.light_position_base.w;
#else
    auto base   = max(unpack_mix_float(vertx.base, drawable.base_t), 0.0);
#endif
#if defined(HAS_UNIFORM_u_height)
    const float rawHeight = props.height;
#else
    const float rawHeight = unpack_mix_float(vertx.height, drawable.height_t);
#endif
    // A negative height hides the feature: every vertex lands outside clip space
    if (rawHeight < 0.0) {
        FragmentStage hidden = {};
        hidden.position = float4(-2.0, -2.0, -2.0, 1.0);
        return hidden;
    }
    auto height = max(rawHeight, 0.0);
    const float gradient_base = base;
    const float gradient_height = height;

    // Raise the whole extrusion by the terrain elevation sampled once at the
    // polygon centroid (so it doesn't shear across a slope), and drop
    // ground-level floors slightly so buildings don't hang off a slope
    // (mirrors the GL fill_extrusion.vertex.glsl / maplibre-gl-js)
    const float ele = get_elevation(float2(vertx.centroid), demTexture, demSampler, drawable.dem_coords,
                                    drawable.dem_unpack, drawable.dem_dim, drawable.dem_exaggeration,
                                    drawable.dem_enabled);
    base += ele - (base > 0.0 ? 0.0 : 10.0) * drawable.dem_enabled;
    height += ele;

    const float3 normal = float3(0.0, 0.0, 1.0);
    const float t = 1.0;
    const float z = (t != 0.0) ? height : base;     // TODO: This would come out wrong on GL for negative values, check it...
    const float2 decimals = unpack_float(float(vertx.decimals_ed.x / 2)) / 128.0;
    const float2 pos = float2(vertx.pos) + decimals;

#if defined(PROJECTION_GLOBE)
    const float4 position = projectTileFor3D(pos, z, projectionVector[uboIndex]);
#else
    const float4 position = drawable.matrix * float4(pos, z, 1);
#endif

#if defined(OVERDRAW_INSPECTOR)
    return {
        .position = position,
        .color    = half4(1.0),
    };
#endif

#if defined(HAS_UNIFORM_u_color)
    auto color = props.color;
#else
    auto color = unpack_mix_color(vertx.color, drawable.color_t);
#endif
#if defined(HAS_UNIFORM_u_roof_color)
    const float4 roof_color = props.roof_color;
#else
    const float4 roof_color = unpack_mix_color(vertx.roof_color, drawable.roof_color_t);
#endif
#if defined(HAS_UNIFORM_u_facade_style)
    const float facade_style = props.facade_style;
#else
    const float facade_style = unpack_mix_float(vertx.facade_style, drawable.facade_style_t);
#endif
#if defined(HAS_UNIFORM_u_facade_seed)
    const float facade_seed = props.facade_seed;
#else
    const float facade_seed = unpack_mix_float(vertx.facade_seed, drawable.facade_seed_t);
#endif

    FragmentStage out = {};
    out.position = position;
    if (shading.shade_flags.x > 0.0) {
        const ShadedStage shaded = shade_extrusion(pos, normal, t, z, base, height, gradient_base, gradient_height,
                                                   position, color, roof_color, facade_style, facade_seed, drawable,
                                                   props, shading, paintParams);
        out.shaded_color = shaded.color;
        out.ambient = shaded.ambient;
        out.facing = shaded.facing;
        out.sun = shaded.sun;
        out.dark = shaded.dark;
        out.edge = shaded.edge;
        out.wall = shaded.wall;
        out.facade = shaded.facade;
        out.light = shaded.light;
        return out;
    }

    // Relative luminance (how dark/bright is the surface color?)
    const float luminance = color.r * 0.2126 + color.g * 0.7152 + color.b * 0.0722;

    float4 vcolor = float4(0.0, 0.0, 0.0, 1.0);

    // Add slight ambient lighting so no extrusions are totally black
    color += min(float4(0.03, 0.03, 0.03, 1.0), float4(1.0));

    // Calculate cos(theta), where theta is the angle between surface normal and diffuse light ray
    const float directionalFraction = clamp(dot(normal, props.light_position_base.xyz), 0.0, 1.0);

    // Adjust directional so that the range of values for highlight/shading is
    // narrower with lower light intensity and with lighter/brighter surface colors
    const float minDirectional = 1.0 - props.light_intensity;
    const float maxDirectional = max(1.0 - luminance + props.light_intensity, 1.0);
    float directional = mix(minDirectional, maxDirectional, directionalFraction);

    // Add gradient along z axis of side surfaces
    if (normal.z == 0.0) {
        // This avoids another branching statement, but multiplies by a constant of 0.84 if no
        // vertical gradient, and otherwise calculates the gradient based on base + height
        // TODO: If we're optimizing to the level of avoiding branches, we should pre-compute
        //       the square root when height is a uniform.
        const float fMin = mix(0.7, 0.98, 1.0 - props.light_intensity);
        const float factor = clamp((t + base) * pow(height / 150.0, 0.5), fMin, 1.0);
        directional *= (1.0 - props.vertical_gradient) + (props.vertical_gradient * factor);
    }

    // Assign final color based on surface + ambient light color, diffuse light directional,
    // and light color with lower bounds adjusted to hue of light so that shading is tinted
    // with the complementary (opposite) color to the light color
    const float3 light_color = props.light_color_pad.rgb;
    const float3 minLight = mix(0.0, 0.3, 1.0 - light_color.rgb);
    vcolor += float4(clamp(color.rgb * directional * light_color.rgb, minLight, 1.0), 0.0);

    out.color = half4(vcolor * props.opacity);
    return out;
}

fragment FragmentOutput fragmentMain(FragmentStage in [[stage_in]],
                                     device const ShadingUBO& shading [[buffer(idFillExtrusionShadingUBO)]],
                                     depth2d<float, access::sample> sunMap [[texture(1)]],
                                     sampler sunSampler [[sampler(1)]],
                                     texture2d<float, access::sample> lightsMap [[texture(3)]],
                                     sampler lightsSampler [[sampler(3)]]) {
#if !defined(OVERDRAW_INSPECTOR)
    if (shading.shade_flags.x > 0.0) {
        return {shade_extrusion_fragment(in.shaded_color, in.ambient, in.facing, in.sun, in.dark, in.edge, in.wall,
                                         in.facade, in.light, shading, sunMap, sunSampler, lightsMap, lightsSampler)};
    }
#endif
    return { in.color/*, in.position.z*/ };
}
)";
};

template <>
struct ShaderSource<BuiltIn::FillExtrusionInstancedShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "FillExtrusionInstancedShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 1> attributes;
    static const std::array<AttributeInfo, 8> instanceAttributes;
    static const std::array<TextureInfo, 4> textures;

    static constexpr auto prelude = fillExtrusionShaderPrelude;
    static constexpr auto source = R"(

struct VertexStage {
    short2 pos [[attribute(0)]];

#if !defined(HAS_UNIFORM_u_color)
    float4 color [[attribute(3)]];
#endif
#if !defined(HAS_UNIFORM_u_base)
    float2 base [[attribute(4)]];
#endif
#if !defined(HAS_UNIFORM_u_height)
    float2 height [[attribute(5)]];
#endif

#if !defined(HAS_UNIFORM_u_roof_color)
    float4 roof_color [[attribute(6)]];
#endif
#if !defined(HAS_UNIFORM_u_facade_style)
    float2 facade_style [[attribute(7)]];
#endif
#if !defined(HAS_UNIFORM_u_facade_seed)
    float2 facade_seed [[attribute(8)]];
#endif
};

// Aliases the 12-byte FillExtrusionLayoutVertex (shared vertex buffer used as
// the instance buffer); centroid_pos is the polygon centroid for terrain
// elevation. Keep the layout in sync with the C++ struct and the Vulkan
// OutlineInstance.
struct OutlineInstance {
    short2 pos;
    ushort2 decimals_ed;
    short2 centroid_pos;
    char4 wall_normals;
};

struct FragmentStage {
    float4 position [[position, invariant]];
    half4 color;
    // The shading's
    float4 shaded_color;
    float3 ambient;
    float facing;
    float4 sun;
    float dark;
    float3 edge;
    float3 wall;
    float2 facade;
    float2 light;
};

struct FragmentOutput {
    half4 color [[color(0)]];
    //float depth [[depth(less)]]; // Write depth value if it's less than what's already there
};

FragmentStage vertex vertexMain(thread const VertexStage vertx [[stage_in]],
                                device const uint32_t& uboIndex [[buffer(idGlobalUBOIndex)]],
                                device const FillExtrusionDrawableUBO* drawableVector [[buffer(idFillExtrusionDrawableUBO)]],
                                device const ProjectionUBO* projectionVector [[buffer(idProjectionUBO)]],
                                device const FillExtrusionPropsUBO& props [[buffer(idFillExtrusionPropsUBO)]],
                                device const ShadingUBO& shading [[buffer(idFillExtrusionShadingUBO)]],
                                device const GlobalPaintParamsUBO& paintParams [[buffer(idGlobalPaintParamsUBO)]],
                                uint instanceID [[ instance_id ]],
                                device const OutlineInstance* outline [[buffer(fillExtrusionUBOCount + 1)]],
                                texture2d<float, access::sample> demTexture [[texture(0)]],
                                sampler demSampler [[sampler(0)]]) {

    bool isDiscarded = glMod(float(outline[instanceID].decimals_ed.x), 2.0) > 0.0;
    if (isDiscarded) {
        FragmentStage discarded = {};
        discarded.position = float4(0.0);
        return discarded;
    }

    device const FillExtrusionDrawableUBO& drawable = drawableVector[uboIndex];

#if defined(HAS_UNIFORM_u_base)
    auto base   = props.light_position_base.w;
#else
    auto base   = max(unpack_mix_float(vertx.base, drawable.base_t), 0.0);
#endif
#if defined(HAS_UNIFORM_u_height)
    const float rawHeight = props.height;
#else
    const float rawHeight = unpack_mix_float(vertx.height, drawable.height_t);
#endif
    // A negative height hides the feature: every vertex lands outside clip space
    if (rawHeight < 0.0) {
        FragmentStage hidden = {};
        hidden.position = float4(-2.0, -2.0, -2.0, 1.0);
        return hidden;
    }
    auto height = max(rawHeight, 0.0);
    const float gradient_base = base;
    const float gradient_height = height;

    // Same rigid whole-building lift as the roof shader: elevation at the
    // polygon centroid (from the aliased instance record), so walls and roof
    // stay attached on a slope
    const float ele = get_elevation(float2(outline[instanceID].centroid_pos), demTexture, demSampler,
                                    drawable.dem_coords, drawable.dem_unpack, drawable.dem_dim,
                                    drawable.dem_exaggeration, drawable.dem_enabled);
    base += ele - (base > 0.0 ? 0.0 : 10.0) * drawable.dem_enabled;
    height += ele;

    const float2 p1 = float2(outline[instanceID + 0].pos) + unpack_float(float(outline[instanceID + 0].decimals_ed.x / 2)) / 128.0;
    const float2 p2 = float2(outline[instanceID + 1].pos) + unpack_float(float(outline[instanceID + 1].decimals_ed.x / 2)) / 128.0;
    const float2 edgevector = normalize(p2 - p1);

    // A rounded corner's walls carry their normals at both ends, blended so the arc is lit as one curve.
    const char4 wallNormals = outline[instanceID].wall_normals;
    const float2 wallNormal = float2(vertx.pos.x == 0.0 ? wallNormals.xy : wallNormals.zw) / 127.0;
    const float3 normal = any(wallNormals != 0) ? float3(wallNormal, 0.0) : float3(-edgevector.y, edgevector.x, 0.0);
    const float t = float(vertx.pos.y);
    const float z = (t != 0.0) ? height : base;     // TODO: This would come out wrong on GL for negative values, check it...

    const float2 pos = vertx.pos.x == 0.0 ? p1 : p2;
#if defined(PROJECTION_GLOBE)
    const float4 position = projectTileFor3D(pos, z, projectionVector[uboIndex]);
#else
    const float4 position = drawable.matrix * float4(pos, z, 1);
#endif

#if defined(OVERDRAW_INSPECTOR)
    return {
        .position = position,
        .color    = half4(1.0),
    };
#endif

#if defined(HAS_UNIFORM_u_color)
    auto color = props.color;
#else
    auto color = unpack_mix_color(vertx.color, drawable.color_t);
#endif
#if defined(HAS_UNIFORM_u_roof_color)
    const float4 roof_color = props.roof_color;
#else
    const float4 roof_color = unpack_mix_color(vertx.roof_color, drawable.roof_color_t);
#endif
#if defined(HAS_UNIFORM_u_facade_style)
    const float facade_style = props.facade_style;
#else
    const float facade_style = unpack_mix_float(vertx.facade_style, drawable.facade_style_t);
#endif
#if defined(HAS_UNIFORM_u_facade_seed)
    const float facade_seed = props.facade_seed;
#else
    const float facade_seed = unpack_mix_float(vertx.facade_seed, drawable.facade_seed_t);
#endif

    FragmentStage out = {};
    out.position = position;
    if (shading.shade_flags.x > 0.0) {
        const ShadedStage shaded = shade_extrusion(pos, normal, t, z, base, height, gradient_base, gradient_height,
                                                   position, color, roof_color, facade_style, facade_seed, drawable,
                                                   props, shading, paintParams);
        out.shaded_color = shaded.color;
        out.ambient = shaded.ambient;
        out.facing = shaded.facing;
        out.sun = shaded.sun;
        out.dark = shaded.dark;
        out.edge = shaded.edge;
        out.wall = shaded.wall;
        out.facade = shaded.facade;
        out.light = shaded.light;
        return out;
    }

    // Relative luminance (how dark/bright is the surface color?)
    const float luminance = color.r * 0.2126 + color.g * 0.7152 + color.b * 0.0722;

    float4 vcolor = float4(0.0, 0.0, 0.0, 1.0);

    // Add slight ambient lighting so no extrusions are totally black
    color += min(float4(0.03, 0.03, 0.03, 1.0), float4(1.0));

    // Calculate cos(theta), where theta is the angle between surface normal and diffuse light ray
    const float directionalFraction = clamp(dot(normal, props.light_position_base.xyz), 0.0, 1.0);

    // Adjust directional so that the range of values for highlight/shading is
    // narrower with lower light intensity and with lighter/brighter surface colors
    const float minDirectional = 1.0 - props.light_intensity;
    const float maxDirectional = max(1.0 - luminance + props.light_intensity, 1.0);
    float directional = mix(minDirectional, maxDirectional, directionalFraction);

    // Add gradient along z axis of side surfaces
    if (normal.z == 0.0) {
        // This avoids another branching statement, but multiplies by a constant of 0.84 if no
        // vertical gradient, and otherwise calculates the gradient based on base + height
        // TODO: If we're optimizing to the level of avoiding branches, we should pre-compute
        //       the square root when height is a uniform.
        const float fMin = mix(0.7, 0.98, 1.0 - props.light_intensity);
        const float factor = clamp((t + base) * pow(height / 150.0, 0.5), fMin, 1.0);
        directional *= (1.0 - props.vertical_gradient) + (props.vertical_gradient * factor);
    }

    // Assign final color based on surface + ambient light color, diffuse light directional,
    // and light color with lower bounds adjusted to hue of light so that shading is tinted
    // with the complementary (opposite) color to the light color
    const float3 light_color = props.light_color_pad.rgb;
    const float3 minLight = mix(0.0, 0.3, 1.0 - light_color.rgb);
    vcolor += float4(clamp(color.rgb * directional * light_color.rgb, minLight, 1.0), 0.0);

    out.color = half4(vcolor * props.opacity);
    return out;
}

fragment FragmentOutput fragmentMain(FragmentStage in [[stage_in]],
                                     device const ShadingUBO& shading [[buffer(idFillExtrusionShadingUBO)]],
                                     depth2d<float, access::sample> sunMap [[texture(1)]],
                                     sampler sunSampler [[sampler(1)]],
                                     texture2d<float, access::sample> lightsMap [[texture(3)]],
                                     sampler lightsSampler [[sampler(3)]]) {
#if !defined(OVERDRAW_INSPECTOR)
    if (shading.shade_flags.x > 0.0) {
        return {shade_extrusion_fragment(in.shaded_color, in.ambient, in.facing, in.sun, in.dark, in.edge, in.wall,
                                         in.facade, in.light, shading, sunMap, sunSampler, lightsMap, lightsSampler)};
    }
#endif
    return { in.color/*, in.position.z*/ };
}
)";
};

template <>
struct ShaderSource<BuiltIn::FillExtrusionPatternShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "FillExtrusionPatternShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 7> attributes;
    static constexpr std::array<AttributeInfo, 0> instanceAttributes{};
    static const std::array<TextureInfo, 2> textures;

    static constexpr auto prelude = fillExtrusionShaderPrelude;
    static constexpr auto source = R"(

struct VertexStage {
    short2 pos [[attribute(0)]];
    ushort2 decimals_ed [[attribute(1)]];

#if !defined(HAS_UNIFORM_u_base)
    float2 base [[attribute(2)]];
#endif
#if !defined(HAS_UNIFORM_u_height)
    float2 height [[attribute(3)]];
#endif
#if !defined(HAS_UNIFORM_u_pattern_from)
    ushort4 pattern_from [[attribute(4)]];
#endif
#if !defined(HAS_UNIFORM_u_pattern_to)
    ushort4 pattern_to [[attribute(5)]];
#endif

    // Polygon centroid, for the terrain elevation lookup
    short2 centroid [[attribute(6)]];
};

struct FragmentStage {
    float4 position [[position, invariant]];
    float4 lighting;
    float2 pos_a;
    float2 pos_b;

#if !defined(HAS_UNIFORM_u_pattern_from)
    half4 pattern_from;
#endif
#if !defined(HAS_UNIFORM_u_pattern_to)
    half4 pattern_to;
#endif
};

struct FragmentOutput {
    half4 color [[color(0)]];
    //float depth [[depth(less)]]; // Write depth value if it's less than what's already there
};

FragmentStage vertex vertexMain(thread const VertexStage vertx [[stage_in]],
                                device const GlobalPaintParamsUBO& paintParams [[buffer(idGlobalPaintParamsUBO)]],
                                device const uint32_t& uboIndex [[buffer(idGlobalUBOIndex)]],
                                device const FillExtrusionDrawableUBO* drawableVector [[buffer(idFillExtrusionDrawableUBO)]],
                                device const ProjectionUBO* projectionVector [[buffer(idProjectionUBO)]],
                                device const FillExtrusionTilePropsUBO* tilePropsVector [[buffer(idFillExtrusionTilePropsUBO)]],
                                device const FillExtrusionPropsUBO& props [[buffer(idFillExtrusionPropsUBO)]],
                                texture2d<float, access::sample> demTexture [[texture(1)]],
                                sampler demSampler [[sampler(1)]]) {

    device const FillExtrusionDrawableUBO& drawable = drawableVector[uboIndex];
    device const FillExtrusionTilePropsUBO& tileProps = tilePropsVector[uboIndex];

#if defined(HAS_UNIFORM_u_base)
    const auto base   = props.light_position_base.w;
#else
    const auto base   = max(unpack_mix_float(vertx.base, drawable.base_t), 0.0);
#endif
#if defined(HAS_UNIFORM_u_height)
    const float rawHeight = props.height;
#else
    const float rawHeight = unpack_mix_float(vertx.height, drawable.height_t);
#endif
    // A negative height hides the feature: every vertex lands outside clip space
    if (rawHeight < 0.0) {
        FragmentStage hidden = {};
        hidden.position = float4(-2.0, -2.0, -2.0, 1.0);
        return hidden;
    }
    const auto height = max(rawHeight, 0.0);

    const float3 normal = float3(0.0, 0.0, 1.0);
    const float t = 1.0;
    const float z = (t != 0.0) ? height : base;     // TODO: This would come out wrong on GL for negative values, check it...
    const float2 decimals = unpack_float(float(vertx.decimals_ed.x / 2)) / 128.0;

#if defined(PROJECTION_GLOBE)
    const float4 position = projectTileFor3D(float2(vertx.pos) + decimals, z, projectionVector[uboIndex]);
#else
    // Raise the extrusion by the terrain elevation sampled once at the polygon centroid, and
    // drop ground-level floors slightly so buildings don't hang off a slope (as the plain
    // extrusion shader does). The pattern position and the side gradient keep the height
    // above the ground, so the pattern does not shift with the terrain.
    const float ele = get_elevation(float2(vertx.centroid), demTexture, demSampler, drawable.dem_coords,
                                    drawable.dem_unpack, drawable.dem_dim, drawable.dem_exaggeration,
                                    drawable.dem_enabled);
    const float lifted_z = z + ele - (t != 0.0 || base > 0.0 ? 0.0 : 10.0) * drawable.dem_enabled;

    const float4 position = drawable.matrix * float4(float2(vertx.pos) + decimals, lifted_z, 1);
#endif

#if defined(OVERDRAW_INSPECTOR)
    return {
        .position       = position,
        .lighting       = float4(1.0),
        .pattern_from   = float4(1.0),
        .pattern_to     = float4(1.0),
        .pos_a          = float2(1.0),
        .pos_b          = float2(1.0),
    };
#endif

#if defined(HAS_UNIFORM_u_pattern_from)
    const auto pattern_from = tileProps.pattern_from;
#else
    const auto pattern_from = float4(vertx.pattern_from);
#endif
#if defined(HAS_UNIFORM_u_pattern_to)
    const auto pattern_to   = tileProps.pattern_to;
#else
    const auto pattern_to   = float4(vertx.pattern_to);
#endif

    const float2 pattern_tl_a = pattern_from.xy;
    const float2 pattern_br_a = pattern_from.zw;
    const float2 pattern_tl_b = pattern_to.xy;
    const float2 pattern_br_b = pattern_to.zw;

    const float pixelRatio = paintParams.pixel_ratio;
    const float tileZoomRatio = drawable.tile_ratio;
    const float fromScale = props.from_scale;
    const float toScale = props.to_scale;

    const float2 display_size_a = float2((pattern_br_a.x - pattern_tl_a.x) / pixelRatio, (pattern_br_a.y - pattern_tl_a.y) / pixelRatio);
    const float2 display_size_b = float2((pattern_br_b.x - pattern_tl_b.x) / pixelRatio, (pattern_br_b.y - pattern_tl_b.y) / pixelRatio);

    const float2 pos = float2(vertx.pos); // extrusion top

    float4 lighting = float4(0.0, 0.0, 0.0, 1.0);
    float directional = clamp(dot(normal, props.light_position_base.xyz), 0.0, 1.0);
    directional = mix((1.0 - props.light_intensity), max((0.5 + props.light_intensity), 1.0), directional);

    if (normal.z == 0.0) {
        // This avoids another branching statement, but multiplies by a constant of 0.84 if no vertical gradient,
        // and otherwise calculates the gradient based on base + height
        // TODO: If we're optimizing to the level of avoiding branches, we should pre-compute
        //       the square root when height is a uniform.
        const float fMin = mix(0.7, 0.98, 1.0 - props.light_intensity);
        const float factor = clamp((t + base) * pow(height / 150.0, 0.5), fMin, 1.0);
        directional *= (1.0 - props.vertical_gradient) + (props.vertical_gradient * factor);
    }

    lighting.rgb += clamp(directional * props.light_color_pad.rgb, mix(float3(0.0), float3(0.3), 1.0 - props.light_color_pad.rgb), float3(1.0));
    lighting *= props.opacity;

    return {
        .position       = position,
        .lighting       = lighting,
#if !defined(HAS_UNIFORM_u_pattern_from)
        .pattern_from   = half4(pattern_from),
#endif
#if !defined(HAS_UNIFORM_u_pattern_from)
        .pattern_to     = half4(pattern_to),
#endif
        .pos_a          = get_pattern_pos(drawable.pixel_coord_upper, drawable.pixel_coord_lower, fromScale * display_size_a, tileZoomRatio, pos),
        .pos_b          = get_pattern_pos(drawable.pixel_coord_upper, drawable.pixel_coord_lower, toScale * display_size_b, tileZoomRatio, pos),
    };
}

fragment FragmentOutput fragmentMain(FragmentStage in [[stage_in]],
                                     device const uint32_t& uboIndex [[buffer(idGlobalUBOIndex)]],
                                     device const FillExtrusionTilePropsUBO* tilePropsVector [[buffer(idFillExtrusionTilePropsUBO)]],
                                     device const FillExtrusionPropsUBO& props [[buffer(idFillExtrusionPropsUBO)]],
                                     texture2d<float, access::sample> image0 [[texture(0)]],
                                     sampler image0_sampler [[sampler(0)]]) {
#if defined(OVERDRAW_INSPECTOR)
    return {half4(1.0)/*, in.position.z*/};
#endif

    device const FillExtrusionTilePropsUBO& tileProps = tilePropsVector[uboIndex];

#if defined(HAS_UNIFORM_u_pattern_from)
    const auto pattern_from = float4(tileProps.pattern_from);
#else
    const auto pattern_from = float4(in.pattern_from);
#endif
#if defined(HAS_UNIFORM_u_pattern_to)
    const auto pattern_to = float4(tileProps.pattern_to);
#else
    const auto pattern_to = float4(in.pattern_to);
#endif

    const float2 pattern_tl_a = pattern_from.xy;
    const float2 pattern_br_a = pattern_from.zw;
    const float2 pattern_tl_b = pattern_to.xy;
    const float2 pattern_br_b = pattern_to.zw;

    const float2 imagecoord = glMod(in.pos_a, 1.0);
    const float2 pos = mix(pattern_tl_a / tileProps.texsize, pattern_br_a / tileProps.texsize, imagecoord);
    const float4 color1 = image0.sample(image0_sampler, pos);

    const float2 imagecoord_b = glMod(in.pos_b, 1.0);
    const float2 pos2 = mix(pattern_tl_b / tileProps.texsize, pattern_br_b / tileProps.texsize, imagecoord_b);
    const float4 color2 = image0.sample(image0_sampler, pos2);

    return {half4(mix(color1, color2, props.fade) * in.lighting)/*, in.position.z*/};
}
)";
};

template <>
struct ShaderSource<BuiltIn::FillExtrusionPatternInstancedShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "FillExtrusionPatternInstancedShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 1> attributes;
    static const std::array<AttributeInfo, 6> instanceAttributes;
    static const std::array<TextureInfo, 2> textures;

    static constexpr auto prelude = fillExtrusionShaderPrelude;
    static constexpr auto source = R"(

struct VertexStage {
    short2 pos [[attribute(0)]];

#if !defined(HAS_UNIFORM_u_base)
    float2 base [[attribute(3)]];
#endif
#if !defined(HAS_UNIFORM_u_height)
    float2 height [[attribute(4)]];
#endif
#if !defined(HAS_UNIFORM_u_pattern_from)
    ushort4 pattern_from [[attribute(5)]];
#endif
#if !defined(HAS_UNIFORM_u_pattern_to)
    ushort4 pattern_to [[attribute(6)]];
#endif
};

// Aliases the 12-byte FillExtrusionLayoutVertex (shared vertex buffer used as
// the instance buffer); centroid_pos is the polygon centroid for terrain
// elevation. Keep the layout in sync with the C++ struct and the Vulkan
// OutlineInstance.
struct OutlineInstance {
    short2 pos;
    ushort2 decimals_ed;
    short2 centroid_pos;
    char4 wall_normals;
};

struct FragmentStage {
    float4 position [[position, invariant]];
    float4 lighting;
    float2 pos_a;
    float2 pos_b;

#if !defined(HAS_UNIFORM_u_pattern_from)
    half4 pattern_from;
#endif
#if !defined(HAS_UNIFORM_u_pattern_to)
    half4 pattern_to;
#endif
};

struct FragmentOutput {
    half4 color [[color(0)]];
    //float depth [[depth(less)]]; // Write depth value if it's less than what's already there
};

FragmentStage vertex vertexMain(thread const VertexStage vertx [[stage_in]],
                                device const GlobalPaintParamsUBO& paintParams [[buffer(idGlobalPaintParamsUBO)]],
                                device const uint32_t& uboIndex [[buffer(idGlobalUBOIndex)]],
                                device const FillExtrusionDrawableUBO* drawableVector [[buffer(idFillExtrusionDrawableUBO)]],
                                device const ProjectionUBO* projectionVector [[buffer(idProjectionUBO)]],
                                device const FillExtrusionTilePropsUBO* tilePropsVector [[buffer(idFillExtrusionTilePropsUBO)]],
                                device const FillExtrusionPropsUBO& props [[buffer(idFillExtrusionPropsUBO)]],
                                uint instanceID [[ instance_id ]],
                                device const OutlineInstance* outline [[buffer(fillExtrusionUBOCount + 1)]],
                                texture2d<float, access::sample> demTexture [[texture(1)]],
                                sampler demSampler [[sampler(1)]]) {

    bool isDiscarded = glMod(float(outline[instanceID].decimals_ed.x), 2.0) > 0.0;
    if (isDiscarded) {
        return {
            .position       = float4(0.0),
            .lighting       = float4(0.0),
            .pos_a          = float2(0.0),
            .pos_b          = float2(0.0),

#if !defined(HAS_UNIFORM_u_pattern_from)
            .pattern_from   = half4(0.0),
#endif
#if !defined(HAS_UNIFORM_u_pattern_to)
            .pattern_to     = half4(0.0),
#endif
        };
    }

    device const FillExtrusionDrawableUBO& drawable = drawableVector[uboIndex];
    device const FillExtrusionTilePropsUBO& tileProps = tilePropsVector[uboIndex];

#if defined(HAS_UNIFORM_u_base)
    const auto base   = props.light_position_base.w;
#else
    const auto base   = max(unpack_mix_float(vertx.base, drawable.base_t), 0.0);
#endif
#if defined(HAS_UNIFORM_u_height)
    const float rawHeight = props.height;
#else
    const float rawHeight = unpack_mix_float(vertx.height, drawable.height_t);
#endif
    // A negative height hides the feature: every vertex lands outside clip space
    if (rawHeight < 0.0) {
        FragmentStage hidden = {};
        hidden.position = float4(-2.0, -2.0, -2.0, 1.0);
        return hidden;
    }
    const auto height = max(rawHeight, 0.0);

    const float2 p1 = float2(outline[instanceID + 0].pos) + unpack_float(float(outline[instanceID + 0].decimals_ed.x / 2)) / 128.0;
    const float2 p2 = float2(outline[instanceID + 1].pos) + unpack_float(float(outline[instanceID + 1].decimals_ed.x / 2)) / 128.0;
    const float2 edgevector = normalize(p2 - p1);

    // A rounded corner's walls carry their normals at both ends, blended so the arc is lit as one curve.
    const char4 wallNormals = outline[instanceID].wall_normals;
    const float2 wallNormal = float2(vertx.pos.x == 0.0 ? wallNormals.xy : wallNormals.zw) / 127.0;
    const float3 normal = any(wallNormals != 0) ? float3(wallNormal, 0.0) : float3(-edgevector.y, edgevector.x, 0.0);
    const float edgedistance = outline[instanceID + 1 - vertx.pos.x].decimals_ed.y;
    const float t = float(vertx.pos.y);
    const float z = (t != 0.0) ? height : base;     // TODO: This would come out wrong on GL for negative values, check it...

#if defined(PROJECTION_GLOBE)
    const float4 position = projectTileFor3D(vertx.pos.x == 0.0 ? p1 : p2, z, projectionVector[uboIndex]);
#else
    // Same rigid whole-building lift as the plain instanced shader: elevation at the polygon
    // centroid (from the aliased instance record). The pattern position and the side gradient
    // keep the height above the ground, so the pattern does not shift with the terrain.
    const float ele = get_elevation(float2(outline[instanceID].centroid_pos), demTexture, demSampler,
                                    drawable.dem_coords, drawable.dem_unpack, drawable.dem_dim,
                                    drawable.dem_exaggeration, drawable.dem_enabled);
    const float lifted_z = z + ele - (t != 0.0 || base > 0.0 ? 0.0 : 10.0) * drawable.dem_enabled;

    const float4 position = drawable.matrix * float4(vertx.pos.x == 0.0 ? p1 : p2, lifted_z, 1);
#endif

#if defined(OVERDRAW_INSPECTOR)
    return {
        .position       = position,
        .lighting       = float4(1.0),
        .pos_a          = float2(1.0),
        .pos_b          = float2(1.0),

#if !defined(HAS_UNIFORM_u_pattern_from)
        .pattern_from   = half4(1.0),
#endif
#if !defined(HAS_UNIFORM_u_pattern_to)
        .pattern_to     = half4(1.0),
#endif
    };
#endif

#if defined(HAS_UNIFORM_u_pattern_from)
    const auto pattern_from = tileProps.pattern_from;
#else
    const auto pattern_from = float4(vertx.pattern_from);
#endif
#if defined(HAS_UNIFORM_u_pattern_to)
    const auto pattern_to   = tileProps.pattern_to;
#else
    const auto pattern_to   = float4(vertx.pattern_to);
#endif

    const float2 pattern_tl_a = pattern_from.xy;
    const float2 pattern_br_a = pattern_from.zw;
    const float2 pattern_tl_b = pattern_to.xy;
    const float2 pattern_br_b = pattern_to.zw;

    const float pixelRatio = paintParams.pixel_ratio;
    const float tileZoomRatio = drawable.tile_ratio;
    const float fromScale = props.from_scale;
    const float toScale = props.to_scale;

    const float2 display_size_a = float2((pattern_br_a.x - pattern_tl_a.x) / pixelRatio, (pattern_br_a.y - pattern_tl_a.y) / pixelRatio);
    const float2 display_size_b = float2((pattern_br_b.x - pattern_tl_b.x) / pixelRatio, (pattern_br_b.y - pattern_tl_b.y) / pixelRatio);

    const float2 pos = float2(edgedistance, z * drawable.height_factor); // extrusion side

    float4 lighting = float4(0.0, 0.0, 0.0, 1.0);
    float directional = clamp(dot(normal, props.light_position_base.xyz), 0.0, 1.0);
    directional = mix((1.0 - props.light_intensity), max((0.5 + props.light_intensity), 1.0), directional);

    if (normal.z == 0.0) {
        // This avoids another branching statement, but multiplies by a constant of 0.84 if no vertical gradient,
        // and otherwise calculates the gradient based on base + height
        // TODO: If we're optimizing to the level of avoiding branches, we should pre-compute
        //       the square root when height is a uniform.
        const float fMin = mix(0.7, 0.98, 1.0 - props.light_intensity);
        const float factor = clamp((t + base) * pow(height / 150.0, 0.5), fMin, 1.0);
        directional *= (1.0 - props.vertical_gradient) + (props.vertical_gradient * factor);
    }

    lighting.rgb += clamp(directional * props.light_color_pad.rgb, mix(float3(0.0), float3(0.3), 1.0 - props.light_color_pad.rgb), float3(1.0));
    lighting *= props.opacity;

    return {
        .position       = position,
        .lighting       = lighting,
        .pos_a          = get_pattern_pos(drawable.pixel_coord_upper, drawable.pixel_coord_lower, fromScale * display_size_a, tileZoomRatio, pos),
        .pos_b          = get_pattern_pos(drawable.pixel_coord_upper, drawable.pixel_coord_lower, toScale * display_size_b, tileZoomRatio, pos),

#if !defined(HAS_UNIFORM_u_pattern_from)
        .pattern_from   = half4(pattern_from),
#endif
#if !defined(HAS_UNIFORM_u_pattern_to)
        .pattern_to     = half4(pattern_to),
#endif
    };
}

fragment FragmentOutput fragmentMain(FragmentStage in [[stage_in]],
                                     device const uint32_t& uboIndex [[buffer(idGlobalUBOIndex)]],
                                     device const FillExtrusionTilePropsUBO* tilePropsVector [[buffer(idFillExtrusionTilePropsUBO)]],
                                     device const FillExtrusionPropsUBO& props [[buffer(idFillExtrusionPropsUBO)]],
                                     texture2d<float, access::sample> image0 [[texture(0)]],
                                     sampler image0_sampler [[sampler(0)]]) {
#if defined(OVERDRAW_INSPECTOR)
    return {half4(1.0)/*, in.position.z*/};
#endif

    device const FillExtrusionTilePropsUBO& tileProps = tilePropsVector[uboIndex];

#if defined(HAS_UNIFORM_u_pattern_from)
    const auto pattern_from = float4(tileProps.pattern_from);
#else
    const auto pattern_from = float4(in.pattern_from);
#endif
#if defined(HAS_UNIFORM_u_pattern_to)
    const auto pattern_to = float4(tileProps.pattern_to);
#else
    const auto pattern_to = float4(in.pattern_to);
#endif

    const float2 pattern_tl_a = pattern_from.xy;
    const float2 pattern_br_a = pattern_from.zw;
    const float2 pattern_tl_b = pattern_to.xy;
    const float2 pattern_br_b = pattern_to.zw;

    const float2 imagecoord = glMod(in.pos_a, 1.0);
    const float2 pos = mix(pattern_tl_a / tileProps.texsize, pattern_br_a / tileProps.texsize, imagecoord);
    const float4 color1 = image0.sample(image0_sampler, pos);

    const float2 imagecoord_b = glMod(in.pos_b, 1.0);
    const float2 pos2 = mix(pattern_tl_b / tileProps.texsize, pattern_br_b / tileProps.texsize, imagecoord_b);
    const float4 color2 = image0.sample(image0_sampler, pos2);

    return {half4(mix(color1, color2, props.fade) * in.lighting)/*, in.position.z*/};
}
)";
};

} // namespace shaders
} // namespace mln
