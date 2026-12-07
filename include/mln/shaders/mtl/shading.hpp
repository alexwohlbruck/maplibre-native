#pragma once

#include <mln/shaders/shading_ubo.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/mtl/shader_program.hpp>

namespace mln {
namespace shaders {

/// The shading's receivers (`sun_shade`, `ground_occlusion`, `lamp_light`, `ground_shade`) and the built-in facades
/// (`shade_wall`, `wall_light`), shared by the terrain, the extrusions, the flat ground and the cast pass. The GLSL is
/// `shaders/_shading.glsl` and `shaders/_facade.glsl`.
#define MLN_SHADING_MSL_PRELUDE \
    R"(

struct alignas(16) ShadingUBO {
    /*   0 */ float4 sun;              // strength (0: no sun map), a texel in uv, the depth a texel spans
    /*  16 */ float4 occlusion_ground; // occlusion strength and power, ground slope, ground shadow alpha
    /*  32 */ float4 shadow_color;
    /*  48 */ float4 light;            // spill colour at the lamplight's strength, that strength
    /*  64 */ float4 shade;            // foot darkness, its band, roofline edge, edge width (device px)
    /*  80 */ float4 sun_tint;         // rgb, wall rise
    /*  96 */ float4 sky_tint;         // rgb, roof lift
    /* 112 */ float4 shade_flags;      // extrusions shaded, facades, lamplight height (metres)
    /* 128 */ float4 glass;            // rgb, glass mix
    /* 144 */ float4 window_light;     // rgb, window glow
    /* 160 */ float4 facade;           // night, lit share
    /* 176 */
};
static_assert(sizeof(ShadingUBO) == 11 * 16, "wrong size");

// Metres a grounded extrusion's roof stands above the highest ground under it, under 3D terrain
constant float GROUND_CLEARANCE = 2.0;

// An extrusion's floor and roof on the lowest ground under it (`ground`: the lowest and highest under the polygon, used
// when `enabled`), a floor at ground level dropped `basement` metres, and a grounded roof clear of the highest ground
inline void stand_on_ground(thread float& base, thread float& height, float2 ground, float enabled, float basement) {
    const bool grounded = base <= 0.0;
    ground *= enabled;
    base = max(base, 0.0) + ground.x - (grounded ? basement : 0.0) * enabled;
    height = max(height, 0.0) + ground.x;
    if (grounded && enabled > 0.0) height = max(height, ground.y + GROUND_CLEARANCE);
}

// The height of a roof (`top`) or floor vertex at `z` (its height or its base), standing as stand_on_ground has it
inline float lifted_on_ground(float z, float top, float base, float2 ground, float enabled) {
    float floor_ = base;
    float roof = z;
    stand_on_ground(floor_, roof, ground, enabled, 10.0);
    return top != 0.0 ? roof : floor_;
}

// The maps are drawn into Metal textures upright, so v runs against the clip y they were drawn at
inline float2 map_uv(float2 uv) {
    return float2(uv.x, 1.0 - uv.y);
}

// 0 lit to 1 in the sun's shadow, for a point in the sun's clip space on a surface at `slope` to the light
inline float sun_shade(float4 p, float slope, device const ShadingUBO& u, depth2d<float, access::sample> map, sampler s) {
    if (u.sun.x <= 0.0) return 0.0;
    const float3 c = p.xyz / p.w * 0.5 + 0.5;
    const float2 edge = abs(c.xy * 2.0 - 1.0);
    const float reach = max(edge.x, edge.y);
    if (reach >= 1.0 || c.z > 1.0) return 0.0;
    const float z = c.z - (0.5 + 1.0 * min(slope, 4.0)) * u.sun.z;
    const float d = 0.75 * u.sun.y;
    // Four filtered taps: a soft edge about three texels wide
    const float lit = map.sample_compare(s, map_uv(c.xy + float2(-d, -d)), z, level(0)) +
                      map.sample_compare(s, map_uv(c.xy + float2(d, -d)), z, level(0)) +
                      map.sample_compare(s, map_uv(c.xy + float2(-d, d)), z, level(0)) +
                      map.sample_compare(s, map_uv(c.xy + float2(d, d)), z, level(0));
    return u.sun.x * (1.0 - lit * 0.25) * (1.0 - smoothstep(0.9, 1.0, reach));
}

// How much the buildings round a point on the ground close it in, 0 to the occlusion's strength
inline float ground_occlusion(float2 uv, device const ShadingUBO& u, texture2d<float, access::sample> map, sampler s) {
    if (u.occlusion_ground.x <= 0.0) return 0.0;
    const float2 edge = abs(uv * 2.0 - 1.0);
    const float reach = max(edge.x, edge.y);
    if (reach >= 1.0) return 0.0;
    const float near = clamp(2.0 * map.sample(s, map_uv(uv), level(0)).r, 0.0, 1.0);
    return u.occlusion_ground.x * pow(near, u.occlusion_ground.y) * (1.0 - smoothstep(0.8, 1.0, reach));
}

// The lamplight at a point of the ground: rgb from lamps, at its strength, and a the share lit buildings spill
inline float4 lamp_light(float2 uv, device const ShadingUBO& u, texture2d<float, access::sample> map, sampler s) {
    if (u.light.a <= 0.0) return float4(0.0);
    const float2 edge = abs(uv * 2.0 - 1.0);
    const float reach = max(edge.x, edge.y);
    if (reach >= 1.0) return float4(0.0);
    const float4 light = map.sample(s, map_uv(uv), level(0)) * (1.0 - smoothstep(0.8, 1.0, reach));
    return float4(light.rgb * u.light.a, light.a);
}

// What the shading lays on the ground at a point, premultiplied: the shadow's tint over all it covers, and the
// lamplight added over them
inline float4 ground_shade(float4 sun, float2 occlusion_uv, device const ShadingUBO& u,
                           depth2d<float, access::sample> sunMap, sampler sunSampler,
                           texture2d<float, access::sample> occlusionMap, sampler occlusionSampler,
                           texture2d<float, access::sample> lightsMap, sampler lightsSampler) {
    const float shadow = sun_shade(sun, u.occlusion_ground.z, u, sunMap, sunSampler) * u.occlusion_ground.w;
    const float occlusion = ground_occlusion(occlusion_uv, u, occlusionMap, occlusionSampler);
    const float4 light = lamp_light(occlusion_uv, u, lightsMap, lightsSampler);
    return float4(u.shadow_color.rgb * shadow + light.rgb + u.light.rgb * light.a,
                  1.0 - (1.0 - shadow) * (1.0 - occlusion));
}

inline float shade_hash(float2 p) {
    float3 q = fract(float3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

// The built-in facades (the web app's facade-shader.ts). Styles: 0 plain, 1 curtain, 2 punched, 3 shopfront,
// 4 industrial, 5 parking, 6 house; 15 unknown, guessed from the height

inline float facade_pulse_int(float x, float d) {
    return floor(x) * d + clamp(fract(x) - 0.5 * (1.0 - d), 0.0, d);
}

// Share of [x - w/2, x + w/2] covered by windows: exact box filter of the train
inline float facade_pulse(float x, float d, float w) {
    w = max(w, 1e-4);
    return (facade_pulse_int(x + 0.5 * w, d) - facade_pulse_int(x - 0.5 * w, d)) / w;
}

inline float facade_between(float y, float lo, float hi, float wy) {
    return clamp((y - lo) / max(wy, 1e-4) + 0.5, 0.0, 1.0) * clamp((hi - y) / max(wy, 1e-4) + 0.5, 0.0, 1.0);
}

inline float facade_lit_share(int s) {
    if (s == 1) return 0.3;
    if (s == 2) return 0.35;
    if (s == 3) return 0.6;
    if (s == 4 || s == 5) return 0.0;
    return 0.3;
}

inline float facade_on(float seed, int s, float lit_share, device const ShadingUBO& u) {
    return step(shade_hash(float2(seed * 61.0, 3.7)), lit_share * facade_lit_share(s) * u.facade.y);
}

inline float facade_guess(float height, float seed) {
    const float r = fract(seed * 13.7);
    if (height < 9.0) return r < 0.6 ? 6.0 : 0.0;
    if (height < 16.0) return r < 0.5 ? 3.0 : r < 0.85 ? 2.0 : 0.0;
    if (height < 45.0) return r < 0.6 ? 2.0 : r < 0.9 ? 1.0 : 0.0;
    return r < 0.7 ? 1.0 : 2.0;
}

// Glass coverage, the share of it lit, and 0 warm to 1 cool light. Fragment only (screen-space derivatives)
inline float3 facade(float along, float up, float height, float seed, float style, float lit_share,
                     device const ShadingUBO& u) {
    const int s = int(style + 0.5);
    if (s == 0 || height < 3.0) return float3(0.0);
    const float storey_m = s == 6 ? 3.0 : 3.8;
    const float levels = max(1.0, floor(height / storey_m + 0.35));
    const float storey = height / levels;
    const float y = up / storey;
    const float wy = fwidth(y);
    // Under about two pixels a storey: flat average, nothing to shimmer
    const float far = smoothstep(0.35, 0.6, wy);
    const float s1 = fract(seed * 7.13), s2 = fract(seed * 3.71);

    float bay = 3.2, dx = 0.5, dy = 0.45, lo = 0.0, hi = levels - 0.3, stretch = 4.0, share = 0.22, cool = 0.0;
    if (s == 1) { bay = 1.6; dx = 0.9; dy = 0.52; stretch = 12.0; share = 0.25; cool = 1.0; }
    else if (s == 3) { hi = height > 14.0 ? hi : 1.0; share = 0.9; stretch = 30.0; }
    else if (s == 4) { dy = 0.22; dx = 0.8; bay = 4.0; lo = levels - 1.0; }
    else if (s == 5) { dy = 0.4; dx = 0.92; bay = 6.0; }
    else if (s != 2) { bay = 4.0; dx = 0.3; dy = 0.38; stretch = 1.0; share = 0.5; }
    const float row_y = y - 0.15;
    float rows = mix(facade_pulse(row_y, dy, wy), dy, far);
    // A shopfront is one tall pane across the ground storey
    if (s == 3 && y < 1.0) rows = facade_between(y, 0.1, 0.85, wy);
    const float x = along / bay;
    const float wx = fwidth(x);
    // Columns only once a bay is six pixels wide; until then each floor is one band
    const float cols = mix(dx, facade_pulse(x, dx, wx), smoothstep(0.25, 0.15, wx));
    const float glass = rows * cols * facade_between(y, lo, hi, wy);

    // Most buildings stay dark; a lit one has a few floors lit in long stretches
    const float on = facade_on(seed, s, lit_share, u);
    const float2 cell = float2(floor(x / stretch + s2 * 5.0), floor(row_y));
    float lit = on * step(shade_hash(cell + seed * 97.0), share * mix(0.6, 1.4, s1));
    lit = mix(lit, on * share, far);
    return float3(glass, lit, cool);
}

inline float3 facade_shade(float3 wall, float3 f, device const ShadingUBO& u) {
    const float3 glass = mix(wall, u.glass.rgb * (0.55 + 0.6 * dot(wall, float3(0.2126, 0.7152, 0.0722))), u.glass.a);
    const float3 light = mix(u.window_light.rgb, float3(0.8, 0.8, 0.76), f.z * 0.5);
    const float3 lit = mix(glass, light, f.y * u.facade.x * u.window_light.a);
    return mix(wall, lit, f.x);
}

// A shaded wall's colour with its facade: `wall` is metres along it, metres up it and the roof's height
inline float3 shade_wall(float3 color, float3 wall, float seed, float style, device const ShadingUBO& u) {
    if (style > 14.5) style = facade_guess(wall.z, seed);
    return facade_shade(color, facade(wall.x, wall.y, wall.z, seed, style, 1.0, u), u);
}

// How much light a building spills on the ground round it, 0 to 1
inline float wall_light(float seed, float style, float height, device const ShadingUBO& u) {
    if (style > 14.5) style = facade_guess(height, seed);
    const int s = int(style + 0.5);
    if (s == 0 || height < 3.0) return 0.0;
    return u.facade.x * facade_on(seed, s, 1.0, u) * (s == 3 ? 1.0 : 0.6);
}

)"

constexpr auto shadingShaderPrelude = MLN_SHADING_MSL_PRELUDE;

/// What the roof and wall cast shaders share
#define MLN_SHADING_CAST_MSL \
    R"(

enum {
    idShadingCastDrawableUBO = drawableReservedUBOCount,
    idShadingCastShadingUBO,
    shadingCastUBOCount
};

struct alignas(16) ShadingCastDrawableUBO {
    /*   0 */ float4x4 matrix;
    /*  64 */ float4 dem_coords;
    /*  80 */ float4 dem_unpack;
    /*  96 */ float dem_dim;
    /* 100 */ float dem_exaggeration;
    /* 104 */ float dem_enabled;
    /* 108 */ float lit;
    /* 112 */ float base_t;
    /* 116 */ float height_t;
    /* 120 */ float facade_style_t;
    /* 124 */ float facade_seed_t;
    /* 128 */ float base;
    /* 132 */ float height;
    /* 136 */ float facade_style;
    /* 140 */ float facade_seed;
    /* 144 */
};
static_assert(sizeof(ShadingCastDrawableUBO) == 9 * 16, "wrong size");

struct FragmentStage {
    float4 position [[position, invariant]];
    float3 lit; // style, hashed seed, height
};

// The paint values an extrusion vertex carries, and where it stands
inline FragmentStage cast_vertex(float2 pos, float top, float2 ground, float base, float height, float style,
                                 float seed, device const ShadingCastDrawableUBO& drawable) {
    FragmentStage out;
    out.lit = float3(style, shade_hash(float2(glMod(seed, 256.0), floor(seed / 256.0)) + 0.5), max(0.0, height));
    if (height < 0.0) {
        out.position = float4(2.0, 2.0, 2.0, 1.0);
        return out;
    }
    // Where the extrusion stands (fill_extrusion.hpp), without its basement
    stand_on_ground(base, height, ground, drawable.dem_enabled, 0.0);
    out.position = drawable.matrix * float4(pos, top > 0.0 ? height : base, 1.0);
    return out;
}

half4 fragment fragmentMain(FragmentStage in [[stage_in]],
                            device const ShadingCastDrawableUBO& drawable [[buffer(idShadingCastDrawableUBO)]],
                            device const ShadingUBO& shading [[buffer(idShadingCastShadingUBO)]]) {
    // What a lit building spills on the ground, into the lamplight's alpha; otherwise its footprint
    if (drawable.lit > 0.0) {
        return half4(0.0, 0.0, 0.0, clamp(wall_light(in.lit.y, in.lit.x, in.lit.z, shading), 0.0, 1.0));
    }
    return half4(1.0);
}

)"

template <>
struct ShaderSource<BuiltIn::ShadingCastShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "ShadingCastShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 7> attributes;
    static constexpr std::array<AttributeInfo, 0> instanceAttributes{};
    static const std::array<TextureInfo, 1> textures;

    static constexpr auto prelude = shadingShaderPrelude;
    static constexpr auto source = MLN_SHADING_CAST_MSL R"(

// The roofs of an extrusion tile (its walls are ShadingCastInstancedShader's): depth from the sun, footprints from
// overhead
struct VertexStage {
    short2 pos [[attribute(0)]];
    ushort2 decimals_ed [[attribute(1)]];
    // The lowest and highest ground under the polygon
    float2 anchor_elevation [[attribute(2)]];
#if !defined(HAS_UNIFORM_u_base)
    float2 base [[attribute(3)]];
#endif
#if !defined(HAS_UNIFORM_u_height)
    float2 height [[attribute(4)]];
#endif
#if !defined(HAS_UNIFORM_u_facade_style)
    float2 facade_style [[attribute(5)]];
#endif
#if !defined(HAS_UNIFORM_u_facade_seed)
    float2 facade_seed [[attribute(6)]];
#endif
};

FragmentStage vertex vertexMain(thread const VertexStage vertx [[stage_in]],
                                device const ShadingCastDrawableUBO& drawable [[buffer(idShadingCastDrawableUBO)]],
                                texture2d<float, access::sample> dem [[texture(0)]],
                                sampler demSampler [[sampler(0)]]) {
#if defined(HAS_UNIFORM_u_base)
    const float base = drawable.base;
#else
    const float base = unpack_mix_float(vertx.base, drawable.base_t);
#endif
#if defined(HAS_UNIFORM_u_height)
    const float height = drawable.height;
#else
    const float height = unpack_mix_float(vertx.height, drawable.height_t);
#endif
#if defined(HAS_UNIFORM_u_facade_style)
    const float style = drawable.facade_style;
#else
    const float style = unpack_mix_float(vertx.facade_style, drawable.facade_style_t);
#endif
#if defined(HAS_UNIFORM_u_facade_seed)
    const float seed = drawable.facade_seed;
#else
    const float seed = unpack_mix_float(vertx.facade_seed, drawable.facade_seed_t);
#endif
    const float2 decimals = unpack_float(float(vertx.decimals_ed.x / 2)) / 128.0;
    return cast_vertex(float2(vertx.pos) + decimals, 1.0, vertx.anchor_elevation, base, height, style, seed, drawable);
}
)";
};

template <>
struct ShaderSource<BuiltIn::ShadingCastInstancedShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "ShadingCastInstancedShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 1> attributes;
    static const std::array<AttributeInfo, 7> instanceAttributes;
    static const std::array<TextureInfo, 1> textures;

    static constexpr auto prelude = shadingShaderPrelude;
    static constexpr auto source = MLN_SHADING_CAST_MSL R"(

// The walls of an extrusion tile, one instance per outline edge, as FillExtrusionInstancedShader draws them
struct VertexStage {
    short2 pos [[attribute(0)]];
#if !defined(HAS_UNIFORM_u_base)
    float2 base [[attribute(3)]];
#endif
#if !defined(HAS_UNIFORM_u_height)
    float2 height [[attribute(4)]];
#endif
#if !defined(HAS_UNIFORM_u_facade_style)
    float2 facade_style [[attribute(5)]];
#endif
#if !defined(HAS_UNIFORM_u_facade_seed)
    float2 facade_seed [[attribute(6)]];
#endif
    // The lowest and highest ground under the polygon, per instance
    float2 anchor_elevation [[attribute(7)]];
};

// The bucket's layout vertex, read as the instance buffer (FillExtrusionInstancedShader's OutlineInstance)
struct OutlineInstance {
    short2 pos;
    ushort2 decimals_ed;
    short2 centroid_pos;
    char4 wall_normals;
};

FragmentStage vertex vertexMain(thread const VertexStage vertx [[stage_in]],
                                device const ShadingCastDrawableUBO& drawable [[buffer(idShadingCastDrawableUBO)]],
                                uint instanceID [[instance_id]],
                                device const OutlineInstance* outline [[buffer(shadingCastUBOCount + 1)]],
                                texture2d<float, access::sample> dem [[texture(0)]],
                                sampler demSampler [[sampler(0)]]) {
    if (glMod(float(outline[instanceID].decimals_ed.x), 2.0) > 0.0) {
        FragmentStage discarded;
        discarded.position = float4(0.0);
        discarded.lit = float3(0.0);
        return discarded;
    }
#if defined(HAS_UNIFORM_u_base)
    const float base = drawable.base;
#else
    const float base = unpack_mix_float(vertx.base, drawable.base_t);
#endif
#if defined(HAS_UNIFORM_u_height)
    const float height = drawable.height;
#else
    const float height = unpack_mix_float(vertx.height, drawable.height_t);
#endif
#if defined(HAS_UNIFORM_u_facade_style)
    const float style = drawable.facade_style;
#else
    const float style = unpack_mix_float(vertx.facade_style, drawable.facade_style_t);
#endif
#if defined(HAS_UNIFORM_u_facade_seed)
    const float seed = drawable.facade_seed;
#else
    const float seed = unpack_mix_float(vertx.facade_seed, drawable.facade_seed_t);
#endif
    const float2 p1 = float2(outline[instanceID + 0].pos) + unpack_float(float(outline[instanceID + 0].decimals_ed.x / 2)) / 128.0;
    const float2 p2 = float2(outline[instanceID + 1].pos) + unpack_float(float(outline[instanceID + 1].decimals_ed.x / 2)) / 128.0;
    return cast_vertex(vertx.pos.x == 0 ? p1 : p2, float(vertx.pos.y), vertx.anchor_elevation, base, height, style, seed,
                       drawable);
}
)";
};

template <>
struct ShaderSource<BuiltIn::ShadingBlurShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "ShadingBlurShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 1> attributes;
    static constexpr std::array<AttributeInfo, 0> instanceAttributes{};
    static const std::array<TextureInfo, 1> textures;

    static constexpr auto prelude = R"(

enum {
    idShadingBlurUBO = drawableReservedUBOCount,
    shadingBlurUBOCount
};

struct alignas(16) ShadingBlurUBO {
    /*  0 */ float2 step; // the step between taps in uv, along the axis blurred
    /*  8 */ float2 blur; // sigma in steps, the mip level read
    /* 16 */
};
static_assert(sizeof(ShadingBlurUBO) == 16, "wrong size");

)";

    static constexpr auto source = R"(

struct VertexStage {
    short2 pos [[attribute(0)]];
};

struct FragmentStage {
    float4 position [[position, invariant]];
    float2 uv;
};

FragmentStage vertex vertexMain(thread const VertexStage vertx [[stage_in]]) {
    const float2 pos = float2(vertx.pos);
    return {.position = float4(pos * 2.0 - 1.0, 0.0, 1.0), .uv = pos};
}

// One axis of the gaussian that softens a map drawn from overhead: footprints into ground occlusion, lamps into pools.
// Read and written upright, as every map is (map_uv)
half4 fragment fragmentMain(FragmentStage in [[stage_in]],
                            device const ShadingBlurUBO& blur [[buffer(idShadingBlurUBO)]],
                            texture2d<float, access::sample> image [[texture(0)]],
                            sampler imageSampler [[sampler(0)]]) {
    float4 sum = float4(0.0);
    float weight = 0.0;
    for (int i = -8; i <= 8; i++) {
        const float w = exp(-0.5 * float(i * i) / (blur.blur.x * blur.blur.x));
        const float2 uv = in.uv + float(i) * blur.step;
        sum += w * image.sample(imageSampler, float2(uv.x, 1.0 - uv.y), level(blur.blur.y));
        weight += w;
    }
    return half4(sum / weight);
}
)";
};

template <>
struct ShaderSource<BuiltIn::ShadingGroundShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "ShadingGroundShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 1> attributes;
    static constexpr std::array<AttributeInfo, 0> instanceAttributes{};
    static const std::array<TextureInfo, 3> textures;

    static constexpr auto prelude = shadingShaderPrelude;
    static constexpr auto source = R"(

enum {
    idShadingGroundDrawableUBO = drawableReservedUBOCount,
    idShadingGroundShadingUBO,
    shadingGroundUBOCount
};

struct alignas(16) ShadingGroundDrawableUBO {
    /*   0 */ float4x4 matrix;
    /*  64 */ float4x4 sun_matrix;
    /* 128 */ float4x4 occlusion_matrix;
    /* 192 */
};
static_assert(sizeof(ShadingGroundDrawableUBO) == 12 * 16, "wrong size");

struct VertexStage {
    short2 pos [[attribute(0)]];
};

struct FragmentStage {
    float4 position [[position, invariant]];
    float4 sun;
    float2 occlusion;
};

// The flat ground the shading reaches, as one quad about the view
FragmentStage vertex vertexMain(thread const VertexStage vertx [[stage_in]],
                                device const ShadingGroundDrawableUBO& drawable [[buffer(idShadingGroundDrawableUBO)]]) {
    const float4 p = float4(float2(vertx.pos), 0.0, 1.0);
    return {.position = drawable.matrix * p, .sun = drawable.sun_matrix * p, .occlusion = (drawable.occlusion_matrix * p).xy};
}

half4 fragment fragmentMain(FragmentStage in [[stage_in]],
                            device const ShadingUBO& shading [[buffer(idShadingGroundShadingUBO)]],
                            depth2d<float, access::sample> sunMap [[texture(0)]],
                            sampler sunSampler [[sampler(0)]],
                            texture2d<float, access::sample> occlusionMap [[texture(1)]],
                            sampler occlusionSampler [[sampler(1)]],
                            texture2d<float, access::sample> lightsMap [[texture(2)]],
                            sampler lightsSampler [[sampler(2)]]) {
    return half4(ground_shade(in.sun, in.occlusion, shading, sunMap, sunSampler, occlusionMap, occlusionSampler,
                              lightsMap, lightsSampler));
}
)";
};

template <>
struct ShaderSource<BuiltIn::LightPoolShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "LightPoolShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 1> attributes;
    static const std::array<AttributeInfo, 2> instanceAttributes;
    static constexpr std::array<TextureInfo, 0> textures{};

    static constexpr auto prelude = R"(

enum {
    idLightPoolUBO = drawableReservedUBOCount,
    lightPoolUBOCount
};

struct alignas(16) LightPoolUBO {
    /*   0 */ float4x4 matrix;
    /*  64 */ float4 local[3];
    /* 112 */ float4 params;
    /* 128 */
};
static_assert(sizeof(LightPoolUBO) == 8 * 16, "wrong size");

)";

    static constexpr auto source = R"(

struct VertexStage {
    float2 corner [[attribute(0)]];
    float4 pool [[attribute(1)]];
    float3 color [[attribute(2)]];
};

struct FragmentStage {
    float4 position [[position, invariant]];
    float2 corner;
    float3 color;
};

// A soft disc of light (the web's `LightPools`): on the ground from overhead, or facing the camera as a glow
FragmentStage vertex vertexMain(thread const VertexStage vertx [[stage_in]],
                                device const LightPoolUBO& u [[buffer(idLightPoolUBO)]]) {
    const float3x3 local = float3x3(u.local[0].xyz, u.local[1].xyz, u.local[2].xyz);
    const float3 centre = local * vertx.pool.xyz;
    float4 position;
    if (u.params.y > 0.0) {
        position = u.matrix * float4(centre, 1.0);
        position.xy += vertx.corner * vertx.pool.w * u.params.x * u.params.yz;
    } else {
        position = u.matrix * float4(centre.xy + vertx.corner * vertx.pool.w * u.params.x, 0.0, 1.0);
    }
    return {.position = position, .corner = vertx.corner, .color = vertx.color};
}

half4 fragment fragmentMain(FragmentStage in [[stage_in]]) {
    const float fall = 1.0 - clamp(length(in.corner), 0.0, 1.0);
    return half4(float4(in.color * fall * fall, 0.0));
}
)";
};

} // namespace shaders
} // namespace mln
