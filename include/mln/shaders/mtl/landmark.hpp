#pragma once

#include <mln/shaders/landmark_layer_ubo.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/mtl/shader_program.hpp>
#include <mln/shaders/mtl/shading.hpp>

namespace mln {
namespace shaders {

/// The landmark layer's blocks and vertex transform, shared by the draw and cast programs (`_landmark.glsl`).
#define MLN_LANDMARK_MSL_PRELUDE \
    R"(

enum {
    idLandmarkPropsUBO = drawableReservedUBOCount,
    idLandmarkShadingUBO,
    idLandmarkDrawableUBO,
    landmarkUBOCount
};

struct alignas(16) LandmarkPropsUBO {
    /*  0 */ float4 light;
    /* 16 */ float4 flavor;
    /* 32 */ float4 foliage_alt;
    /* 48 */
};
static_assert(sizeof(LandmarkPropsUBO) == 3 * 16, "wrong size");

struct alignas(16) LandmarkDrawableUBO {
    /*   0 */ float4x4 matrix;
    /*  64 */ float4x4 sun;
    /* 128 */ float4x4 light_uv;
    /* 192 */ float4x4 node;
    /* 256 */ float4 local[3];
    /* 304 */ float4 turn[3];
    /* 352 */ float4 bounds;
    /* 368 */ float4 eye;
    /* 384 */ float4 ground[13];
    /* 592 */ float4 place;
    /* 608 */ float4 look;
    /* 624 */ float4 palette;
    /* 640 */ float4 draw;
    /* 656 */ float4 colors[16];
    /* 912 */ float4 emissions[16];
    /* 1168 */
};
static_assert(sizeof(LandmarkDrawableUBO) == 73 * 16, "wrong size");

struct LandmarkVertex {
    float3 position [[attribute(0)]];
    float3 normal [[attribute(1)]];
    float2 uv [[attribute(2)]];
    float material [[attribute(3)]];
    float floodlight [[attribute(4)]];
};

inline float3x3 landmark_mat3(const device float4* c) {
    return float3x3(c[0].xyz, c[1].xyz, c[2].xyz);
}

inline float landmark_ground_at(device const LandmarkDrawableUBO& u, int i, int j) {
    const int k = j * 7 + i;
    return u.ground[k / 4][k % 4];
}

// The ground at a plan point, held at the grid's edge beyond it
inline float landmark_ground_under(device const LandmarkDrawableUBO& u, float2 xz) {
    const float2 span = max(u.bounds.zw - u.bounds.xy, float2(1e-3));
    const float2 g = clamp((xz - u.bounds.xy) / span, 0.0, 1.0) * 6.0;
    const int2 c = min(int2(floor(g)), int2(5));
    const float2 f = g - float2(c);
    return mix(mix(landmark_ground_at(u, c.x, c.y), landmark_ground_at(u, c.x + 1, c.y), f.x),
               mix(landmark_ground_at(u, c.x, c.y + 1), landmark_ground_at(u, c.x + 1, c.y + 1), f.x),
               f.y);
}

// The mask, its alpha scaled up with the mip level sampled so a thin lattice keeps its coverage far off
inline bool landmark_cut(float cutoff, float2 uv, texture2d<float, access::sample> mask, sampler s) {
    if (cutoff < 0.0) return false;
    float a = mask.sample(s, uv).a;
    const float2 texels = uv * float2(mask.get_width(), mask.get_height());
    const float2 d = max(abs(dfdx(texels)), abs(dfdy(texels)));
    a *= 1.0 + max(0.0, log2(max(d.x, d.y))) * 0.3;
    return a < cutoff;
}

)"

template <>
struct ShaderSource<BuiltIn::LandmarkShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "LandmarkShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 5> attributes;
    static const std::array<AttributeInfo, 0> instanceAttributes;
    static const std::array<TextureInfo, 3> textures;

    static constexpr auto prelude = MLN_SHADING_MSL_PRELUDE MLN_LANDMARK_MSL_PRELUDE;

    static constexpr auto source = R"(

struct FragmentStage {
    float4 position [[position, invariant]];
    float3 normal;
    float2 uv;
    float floor;
    float3 model;
    float3 model_normal;
    float4 sun;
    float2 light_uv;
    float3 anchor;
    float3 color [[flat]];
    float3 emission [[flat]];
    float role [[flat]];
    float floodlight;
    float above;
};

FragmentStage vertex vertexMain(thread const LandmarkVertex vertx [[stage_in]],
                                device const LandmarkPropsUBO& props [[buffer(idLandmarkPropsUBO)]],
                                device const LandmarkDrawableUBO& u [[buffer(idLandmarkDrawableUBO)]]) {
    const int m = int(vertx.material);
    const float3x3 node = float3x3(u.node[0].xyz, u.node[1].xyz, u.node[2].xyz);
    const float3 p = (u.node * float4(vertx.position, 1.0)).xyz;
    const float3 q = landmark_mat3(u.local) * p;
    const float role = u.emissions[m].a;
    float4 position = u.matrix * float4(q, 1.0);
    // A lamp is drawn lit, at night, or not at all
    if (role == 2.0 && props.flavor.w < 0.5) position = float4(0.0, 0.0, 2.0, 1.0);
    return {
        .position = position,
        .normal = landmark_mat3(u.turn) * (node * vertx.normal),
        .uv = vertx.uv,
        .floor = q.z - u.place.y,
        .model = float3(p.x, p.z, p.y) * u.place.z,
        .model_normal = node * vertx.normal,
        .sun = u.sun * float4(q, 1.0),
        .light_uv = (u.light_uv * float4(q, 1.0)).xy,
        .anchor = q,
        .color = u.colors[m].rgb,
        .emission = u.emissions[m].rgb,
        .role = role,
        .floodlight = vertx.floodlight,
        .above = (p.y - landmark_ground_under(u, p.xz) - u.place.x) * u.place.z,
    };
}

constant float3 LUMA = float3(0.2126, 0.7152, 0.0722);

float landmark_hash3(float3 p) {
    p = fract(p * 0.3183099 + 0.1);
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

float landmark_noise3(float3 x) {
    const float3 i = floor(x);
    float3 f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(landmark_hash3(i), landmark_hash3(i + float3(1, 0, 0)), f.x),
                   mix(landmark_hash3(i + float3(0, 1, 0)), landmark_hash3(i + float3(1, 1, 0)), f.x), f.y),
               mix(mix(landmark_hash3(i + float3(0, 0, 1)), landmark_hash3(i + float3(1, 0, 1)), f.x),
                   mix(landmark_hash3(i + float3(0, 1, 1)), landmark_hash3(i + float3(1, 1, 1)), f.x), f.y),
               f.z);
}

float3 surface_color(float3 base, float role, float3 at, float3 foliage_alt) {
    if (role == 6.0) {
        const float patches = landmark_noise3(at * 0.35);
        base = mix(base, foliage_alt, smoothstep(0.25, 0.75, patches));
        return base * mix(0.88, 1.08, landmark_noise3(at * 1.05 + 7.0));
    }
    if (role == 8.0) return base * mix(0.95, 1.04, landmark_noise3(at * 0.20));
    return base;
}

// The lamplight on the ground under a point, fading with its height over the ground
float3 landmark_lamp_light(float2 uv, float height, device const ShadingUBO& s, texture2d<float, access::sample> map,
                           sampler smp) {
    if (s.light.a <= 0.0) return float3(0.0);
    const float2 edge = abs(uv * 2.0 - 1.0);
    const float reach = max(edge.x, edge.y);
    if (reach >= 1.0) return float3(0.0);
    const float4 light = map.sample(smp, map_uv(uv), level(0));
    return (light.rgb * s.light.a + s.light.rgb * light.a) * (1.0 - smoothstep(0.8, 1.0, reach)) *
           exp(-max(height, 0.0) / max(s.shade_flags.z, 1e-3));
}

fragment float4 fragmentMain(FragmentStage in [[stage_in]],
                             bool front [[front_facing]],
                             device const LandmarkPropsUBO& props [[buffer(idLandmarkPropsUBO)]],
                             device const ShadingUBO& shading [[buffer(idLandmarkShadingUBO)]],
                             device const LandmarkDrawableUBO& u [[buffer(idLandmarkDrawableUBO)]],
                             texture2d<float, access::sample> mask [[texture(0)]],
                             depth2d<float, access::sample> sunMap [[texture(1)]],
                             texture2d<float, access::sample> lightsMap [[texture(2)]],
                             sampler maskSampler [[sampler(0)]],
                             sampler sunSampler [[sampler(1)]],
                             sampler lightsSampler [[sampler(2)]]) {
    if (in.floor < 0.0) discard_fragment();
    if (landmark_cut(u.draw.y, in.uv, mask, maskSampler)) discard_fragment();
    const float cover = 0.35 / max(length(fwidth(in.model)), 1e-4);
    const float alpha = in.role == 3.0 ? min(cover, 1.0)
        : in.role == 4.0 ? min(cover, 1.0) * smoothstep(0.90, 1.60, cover)
        : 1.0;
    if (alpha < 0.02) discard_fragment();
    const float4 paint = u.palette.w > 0.5 ? mask.sample(maskSampler, in.uv) : float4(1.0);
    float3 base = in.color * paint.rgb;
    const float3 own = base;
    const float opacity_in = u.draw.z;
    const bool glass = opacity_in < 1.0;
    const bool neon = in.role == 5.0;
    const bool surface = in.role >= 6.0 && in.role <= 10.0;
    const float harmony_in = u.look.y;
    const float3 pulled = u.palette.rgb * mix(props.flavor.x, 0.95, dot(base, LUMA));
    const float3 toned = min(base * dot(pulled, LUMA) / max(dot(base, LUMA), 0.02), 1.0);
    base = glass || neon ? base
         : surface ? surface_color(base, in.role, in.model, props.foliage_alt.rgb)
         : mix(base + (1.0 - base) * u.look.z, toned, u.look.w);
    const float hi = max(base.r, max(base.g, base.b));
    const float chroma = (hi - min(base.r, min(base.g, base.b))) / max(hi, 0.02);
    const float harmony = mix(max(harmony_in, props.flavor.y), harmony_in, smoothstep(0.08, 0.35, chroma));
    base = mix(base, pulled, neon || surface ? 0.0 : glass ? harmony_in * 0.3 : harmony);
    float3 n = normalize(in.normal);
    if (!front) n = -n;
    const float value = dot(base, LUMA);
    const float facing = clamp(dot(n, normalize(props.light.xyz)), 0.0, 1.0);
    const float in_shadow = facing > 0.0
        ? sun_shade(in.sun, sqrt(1.0 - facing * facing) / max(facing, 0.2), shading, sunMap, sunSampler) : 0.0;
    float directional = clamp(dot(n, props.light.xyz), 0.0, 1.0) * (1.0 - in_shadow);
    directional = mix(1.0 - props.light.w, max(1.0 - value + props.light.w, 1.0), directional);
    if (glass) directional = mix(directional, 1.0, 0.7);
    const float sky = mix(0.84, 1.05, n.z * 0.5 + 0.5);
    float3 shaded = clamp((base + 0.03) * directional * sky * (1.0 - 0.1 * in_shadow), 0.0, 1.0);
    const float height = u.eye.w;
    const float rise = max(in.above, 0.0) / max(height, 1.0);
    const float band_share = max(shading.shade.y, 0.01);
    const float band = rise < band_share ? (exp(-3.0 * rise / band_share) - 0.0498) * 1.0524 : 0.0;
    shaded *= 1.0 - shading.shade.x * band * (1.0 - smoothstep(0.7, 0.95, n.z));
    if (in.role >= 8.0 && in.role <= 10.0) {
        shaded = mix(shaded, base * (1.0 - 0.25 * in_shadow), smoothstep(0.80, 0.97, n.z));
    }
    if (in.role == 1.0) {
        const float3 mn = abs(in.model_normal);
        const bool wall = mn.y < 0.6;
        float3 f = height < 8.0
            ? float3(1.0, 0.5, u.look.x)
            : facade(mn.x > mn.z ? in.model.y : in.model.x, in.model.z, height, u.look.x, height > 36.0 ? 1.0 : 2.0, 2.5,
                     shading);
        f.x = u.draw.x > 0.5 ? 1.0 - paint.a : (wall ? f.x : 1.0);
        if (!wall) f.y = 0.0;
        shaded = facade_shade(shaded, f, shading);
    }
    shaded += (base + 0.06) * landmark_lamp_light(in.light_uv, in.above, shading, lightsMap, lightsSampler);
    const float night = props.flavor.w;
    const float crown_share = u.place.w;
    const float crown = night * smoothstep(height * (1.0 - crown_share), height, in.model.z) * step(0.001, crown_share);
    const float flood = mix(1.0, 0.50, smoothstep(0.2, 0.9, n.z)) * (1.0 - 0.35 * (0.5 - 0.5 * dot(n.xy, float2(0.6, -0.8))));
    shaded = mix(shaded, shading.window_light.rgb * 0.9 * flood, crown * 0.45);
    const float3 floodlit = min(in.color * paint.rgb * float3(0.949, 0.851, 0.722) * flood, 1.0);
    shaded = mix(shaded, floodlit, clamp(in.floodlight, 0.0, 1.0) * night * 0.75);
    if (any(in.emission != float3(0.0))) {
        const float3 lit = pow(shaded, float3(2.2)) + in.emission;
        shaded = pow(clamp(lit, 0.0, 1.0), float3(1.0 / 2.2));
    }
    if (in.role == 2.0) shaded = pow(min(in.emission, 1.0), float3(1.0 / 2.2));
    if (neon) {
        float3 glow = pow(min(pow(own, float3(2.2)) * 1.30 + 0.04, 1.0), float3(1.0 / 2.2));
        glow *= mix(0.70, 1.0, abs(dot(n, normalize(u.eye.xyz - in.anchor))));
        shaded = mix(shaded, glow, night);
    }
    float opacity = opacity_in;
    if (glass) {
        const float facing_eye = abs(dot(n, normalize(u.eye.xyz - in.anchor)));
        opacity = mix(opacity_in, 1.0, 0.85 * pow(1.0 - facing_eye, 3.0));
    }
    const float a = alpha * opacity * props.flavor.z;
    return float4(shaded * a, a);
}
)";
};

template <>
struct ShaderSource<BuiltIn::LandmarkCastShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "LandmarkCastShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 5> attributes;
    static const std::array<AttributeInfo, 0> instanceAttributes;
    static const std::array<TextureInfo, 1> textures;

    static constexpr auto prelude = MLN_LANDMARK_MSL_PRELUDE;

    static constexpr auto source = R"(

struct FragmentStage {
    float4 position [[position, invariant]];
    float2 uv;
    float above;
};

FragmentStage vertex vertexMain(thread const LandmarkVertex vertx [[stage_in]],
                                device const LandmarkDrawableUBO& u [[buffer(idLandmarkDrawableUBO)]]) {
    const float3 p = (u.node * float4(vertx.position, 1.0)).xyz;
    const float3 q = landmark_mat3(u.local) * p;
    float4 position = u.matrix * float4(q, 1.0);
    // Lamps cast nothing
    if (u.emissions[int(vertx.material)].a == 2.0) position = float4(0.0, 0.0, 2.0, 1.0);
    return {
        .position = position,
        .uv = vertx.uv,
        .above = (p.y - landmark_ground_under(u, p.xz) - u.place.x) * u.place.z,
    };
}

fragment float4 fragmentMain(FragmentStage in [[stage_in]],
                             device const LandmarkDrawableUBO& u [[buffer(idLandmarkDrawableUBO)]],
                             texture2d<float, access::sample> mask [[texture(0)]],
                             sampler maskSampler [[sampler(0)]]) {
    // The occlusion seeds the low slab of a model, as the buildings' footprints do
    if (u.draw.w > 0.5 && in.above < -0.5) discard_fragment();
    if (landmark_cut(u.draw.y, in.uv, mask, maskSampler)) discard_fragment();
    return u.draw.w > 0.5 ? float4(1.0 - smoothstep(6.0, 20.0, in.above)) : float4(0.0);
}
)";
};

template <>
struct ShaderSource<BuiltIn::LandmarkGlowShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "LandmarkGlowShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 1> attributes;
    static const std::array<AttributeInfo, 5> instanceAttributes;
    static const std::array<TextureInfo, 0> textures;

    static constexpr auto prelude = R"(

enum {
    idLandmarkGlowUBO = drawableReservedUBOCount,
    landmarkGlowUBOCount
};

struct alignas(16) LandmarkGlowUBO {
    /*   0 */ float4x4 matrix;
    /*  64 */ float4 local[3];
    /* 112 */ float4 glow;
    /* 128 */ float4 params;
    /* 144 */
};
static_assert(sizeof(LandmarkGlowUBO) == 9 * 16, "wrong size");

)";

    static constexpr auto source = R"(

struct VertexStage {
    float2 corner [[attribute(0)]];
    float3 centre [[attribute(1)]];
    float3 u [[attribute(2)]];
    float3 v [[attribute(3)]];
    float4 glow [[attribute(4)]];
    float2 kind [[attribute(5)]];
};

struct FragmentStage {
    float4 position [[position, invariant]];
    float2 at;
    float2 half_extent [[flat]];
    float margin [[flat]];
    float4 glow [[flat]];
    float disc [[flat]];
};

// A lit door's glow (the web's GLOW_VS), or a lit sign's halo card (HALO_VS), pulled toward the camera
FragmentStage vertex vertexMain(thread const VertexStage vertx [[stage_in]],
                                device const LandmarkGlowUBO& g [[buffer(idLandmarkGlowUBO)]]) {
    const float3x3 local = float3x3(g.local[0].xyz, g.local[1].xyz, g.local[2].xyz);
    const float4x4 m = g.matrix;
    const float3 centre = local * vertx.centre;
    const float3 right = normalize(float3(m[0][0], m[1][0], m[2][0]));
    const float3 up = normalize(float3(m[0][1], m[1][1], m[2][1]));
    const float3 away = normalize(float3(m[0][3], m[1][3], m[2][3]));
    if (g.params.x < 0.5) {
        // A door below the flat map's ground is not drawn, so neither is its glow
        if (centre.z < g.params.z - 0.5) {
            return {.position = float4(2.0, 2.0, 2.0, 1.0), .at = float2(0.0), .half_extent = float2(0.0),
                    .margin = 1.0, .glow = float4(0.0), .disc = 1.0};
        }
        const float3 p = centre + (right * vertx.corner.x + up * vertx.corner.y - away) * g.params.y;
        return {.position = g.matrix * float4(p, 1.0), .at = vertx.corner, .half_extent = float2(0.0), .margin = 1.0,
                .glow = g.glow, .disc = 1.0};
    }
    float3 du = local * vertx.u, dv = local * vertx.v;
    float2 extent = float2(length(du), length(dv));
    const bool disc = vertx.kind.y > 0.5;
    if (disc) {
        du = right;
        dv = up;
        extent = float2(extent.x);
    } else {
        du /= max(extent.x, 1e-4);
        dv /= max(extent.y, 1e-4);
    }
    const float margin = vertx.glow.w * length(local[0]);
    const float2 reach = extent + margin;
    const float3 p = centre + du * vertx.corner.x * reach.x + dv * vertx.corner.y * reach.y - away * (disc ? extent.x : 0.5);
    return {
        .position = g.matrix * float4(p, 1.0),
        .at = vertx.corner * reach,
        .half_extent = extent,
        .margin = margin,
        .glow = float4(vertx.glow.rgb, vertx.kind.x * g.glow.a),
        .disc = vertx.kind.y,
    };
}

fragment float4 fragmentMain(FragmentStage in [[stage_in]],
                             device const LandmarkGlowUBO& g [[buffer(idLandmarkGlowUBO)]]) {
    const float d = g.params.x < 0.5 ? length(in.at)
        : in.disc > 0.5 ? max(length(in.at) - in.half_extent.x, 0.0) : length(max(abs(in.at) - in.half_extent, 0.0));
    const float fall = 1.0 - clamp(d / in.margin, 0.0, 1.0);
    const float a = in.glow.a * fall * fall;
    return float4(in.glow.rgb * a, 0.0);
}
)";
};

} // namespace shaders
} // namespace mln
