#pragma once

#include <mln/shaders/object_layer_ubo.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/mtl/shader_program.hpp>
#include <mln/shaders/mtl/shading.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::ObjectShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "ObjectShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 2> attributes;
    static const std::array<AttributeInfo, 5> instanceAttributes;
    static const std::array<TextureInfo, 3> textures;

    static constexpr auto prelude = MLN_SHADING_MSL_PRELUDE R"(

enum {
    idObjectPropsUBO = drawableReservedUBOCount,
    idObjectShadingUBO,
    idObjectDrawableUBO,
    objectUBOCount
};

struct alignas(16) ObjectPropsUBO {
    /*   0 */ float4x4 matrix;
    /*  64 */ float4x4 sun_light;
    /* 128 */ float4x4 light_uv;
    /* 192 */ float4 lighting;
    /* 208 */ float4 clock;
    /* 224 */ float4 shadow;
    /* 240 */ float4 flags;
    /* 256 */
};
static_assert(sizeof(ObjectPropsUBO) == 16 * 16, "wrong size");

struct alignas(16) ObjectDrawableUBO {
    /*  0 */ float4 color;
    /* 16 */ float4 color_alt;
    /* 32 */ float4 crown;
    /* 48 */ float4 flutter;
    /* 64 */
};
static_assert(sizeof(ObjectDrawableUBO) == 4 * 16, "wrong size");

)";

    static constexpr auto source = R"(

struct VertexStage {
    float3 position [[attribute(0)]];
    float3 normal [[attribute(1)]];
    float3 offset [[attribute(2)]];
    float4 shape [[attribute(3)]];
    float2 look [[attribute(4)]];
    float2 slope [[attribute(5)]];
    float2 life [[attribute(6)]];
};

struct FragmentStage {
    float4 position [[position, invariant]];
    float3 color;
    float3 base;
    float3 lamp_base;
    float3 light;
    float leaf;
    float3 grain;
    float4 sun;
    float facing;
};

constant float GROW_SECONDS = 0.45;
constant int RAMP = 48;
constant int STOPS = 6;
constant float PHASE_SPREAD = 13.0 / 365.0;

float growth(float2 life, float now) {
    const float t = clamp((now - life.x) / GROW_SECONDS, 0.0, 1.0);
    const float gone = clamp((now - life.y) / GROW_SECONDS, 0.0, 1.0);
    return (1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t)) * (1.0 - gone * gone);
}

float4 rampStep(texture2d<float, access::sample> ramps, int step, int row, float tint) {
    const float x = tint * float(STOPS - 1);
    const int k = min(int(floor(x)), STOPS - 2);
    const float4 from = ramps.read(uint2(step, row + k));
    return mix(from, ramps.read(uint2(step, row + k + 1)), x - float(k));
}

FragmentStage vertex vertexMain(thread const VertexStage vertx [[stage_in]],
                                device const ObjectPropsUBO& props [[buffer(idObjectPropsUBO)]],
                                device const ObjectDrawableUBO& drawable [[buffer(idObjectDrawableUBO)]],
                                texture2d<float, access::sample> ramps [[texture(0)]]) {
    const float shade = vertx.look.x;
    const float tint = vertx.look.y;
    const float c = cos(vertx.shape.z);
    const float s = sin(vertx.shape.z);
    const int row = int(drawable.color.w);

    float3 m = vertx.position;
    float4 day = float4(0.0, 0.0, 0.0, 1.0);
    const bool seasonal = row >= 0;
    if (seasonal) {
        const float phase = fract(tint * 7.13 + shade * 13.7);
        const float at = fract(props.clock.z + (phase - 0.5) * 2.0 * PHASE_SPREAD) * float(RAMP);
        const int i = int(floor(at)) % RAMP;
        day = mix(rampStep(ramps, i, row, tint), rampStep(ramps, (i + 1) % RAMP, row, tint), fract(at));
        if (drawable.crown.z > 0.0) {
            m = mix(float3(0.0, (drawable.crown.x + drawable.crown.y) * 0.5, 0.0), m, mix(0.6, 1.0, day.a));
        }
    }
    if (drawable.flutter.x > 0.0) {
        const float along = clamp((m.x - drawable.flutter.y) / drawable.flutter.z, 0.0, 1.0);
        m.z += drawable.flutter.x * along * sin(props.clock.x * 6.0 - along * 5.0 + vertx.shape.z * 7.0);
    }
    float3 p = float3(m.x * vertx.shape.w, -m.z, m.y);
    float3 n = float3(vertx.normal.x, -vertx.normal.z, vertx.normal.y);
    p = float3(p.x * c - p.y * s, p.x * s + p.y * c, p.z);
    n = float3(n.x * c - n.y * s, n.x * s + n.y * c, n.z);

    const float grown = growth(vertx.life, props.clock.y);
    const float2 across = p.xy * vertx.shape.y * mix(0.4, 1.0, grown);
    const float3 world = vertx.offset + float3(across, p.z * vertx.shape.x * grown + dot(vertx.slope, across));

    const float3 unit = normalize(n);
    const float sun = dot(unit, props.lighting.xyz) * 0.5 + 0.5;
    const float sky = unit.z * 0.5 + 0.5;
    const float lit = mix(sun, sky, drawable.crown.z > 0.0 ? 0.85 : 0.65);
    const float rise = clamp((vertx.position.y - drawable.crown.x) /
                                 max(drawable.crown.y - drawable.crown.x, 1e-4), 0.0, 1.0);
    const float occlusion = mix(1.0 - drawable.crown.z, 1.0, smoothstep(0.0, 1.0, rise));
    float3 base = mix(drawable.color.rgb, drawable.color_alt.rgb, tint);
    const float leaf = day.a * smoothstep(0.0, 0.5, grown);
    if (seasonal) base = day.rgb;
    const float3 color = base * shade * occlusion * mix(props.lighting.w, 1.0, lit);

    return {
        .position = props.matrix * float4(world, 1.0),
        .color = color,
        .base = base,
        .lamp_base = base * shade + 0.06,
        .light = float3((props.light_uv * float4(world.xy, 0.0, 1.0)).xy, (world.z - vertx.offset.z) / props.clock.w),
        .leaf = leaf,
        .grain = vertx.position * 8.0 + vertx.shape.z * 17.0,
        .sun = props.sun_light * float4(world, 1.0),
        .facing = dot(unit, props.lighting.xyz),
    };
}

float hash3(float3 p) {
    return fract(sin(dot(p, float3(127.1, 311.7, 74.7))) * 43758.5453);
}

float clumps(float3 p) {
    const float3 i = floor(p);
    float3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    const float a = mix(mix(hash3(i), hash3(i + float3(1, 0, 0)), f.x),
                        mix(hash3(i + float3(0, 1, 0)), hash3(i + float3(1, 1, 0)), f.x), f.y);
    const float b = mix(mix(hash3(i + float3(0, 0, 1)), hash3(i + float3(1, 0, 1)), f.x),
                        mix(hash3(i + float3(0, 1, 1)), hash3(i + float3(1, 1, 1)), f.x), f.y);
    return mix(a, b, f.z);
}

fragment float4 fragmentMain(FragmentStage in [[stage_in]],
                             device const ObjectPropsUBO& props [[buffer(idObjectPropsUBO)]],
                             device const ObjectDrawableUBO& drawable [[buffer(idObjectDrawableUBO)]],
                             device const ShadingUBO& shading [[buffer(idObjectShadingUBO)]],
                             depth2d<float, access::sample> sunMap [[texture(1)]],
                             sampler sunSampler [[sampler(1)]],
                             texture2d<float, access::sample> lightsMap [[texture(2)]],
                             sampler lightsSampler [[sampler(2)]]) {
    if (in.leaf < 0.999) {
        const float cover = drawable.color_alt.w > 0.0 ? hash3(float3(floor(in.position.xy), 0.0)) : clumps(in.grain);
        if (cover > in.leaf) discard_fragment();
    }
    const float facing = clamp(in.facing, 0.0, 1.0);
    const float shadowed = sun_shade(in.sun, sqrt(1.0 - facing * facing) / max(facing, 0.2), shading, sunMap, sunSampler);
    const float shade = shading.sun.x > 0.0 ? mix(shading.sun.x, shadowed, smoothstep(-0.3, 0.3, in.facing)) : 0.0;
    float3 lit = in.color;
    if (shading.light.a > 0.0) {
        // The lamplight under it, faded by its height over the ground (the web's `lampLight`, 6 m); a lamp drawn lit
        const float2 uv = in.light.xy;
        const float2 edge = abs(uv * 2.0 - 1.0);
        const float reach = max(edge.x, edge.y);
        if (reach < 1.0) {
            const float4 light = lightsMap.sample(lightsSampler, float2(uv.x, 1.0 - uv.y), level(0.0));
            lit += in.lamp_base * (light.rgb * shading.light.a + shading.light.rgb * light.a) *
                   (1.0 - smoothstep(0.8, 1.0, reach)) * exp(-max(in.light.z, 0.0) / 6.0);
        }
        lit = mix(lit, in.base, drawable.crown.w);
    }
    const float3 color = mix(lit, shading.shadow_color.rgb, shading.occlusion_ground.w * shade);
    return float4(color * props.flags.x, props.flags.x);
}

fragment float4 fragmentMainOpaque(FragmentStage in [[stage_in]],
                                   device const ObjectPropsUBO& props [[buffer(idObjectPropsUBO)]],
                                   device const ObjectDrawableUBO& drawable [[buffer(idObjectDrawableUBO)]],
                                   device const ShadingUBO& shading [[buffer(idObjectShadingUBO)]],
                                   depth2d<float, access::sample> sunMap [[texture(1)]],
                                   sampler sunSampler [[sampler(1)]],
                                   texture2d<float, access::sample> lightsMap [[texture(2)]],
                                   sampler lightsSampler [[sampler(2)]]) {
    const float facing = clamp(in.facing, 0.0, 1.0);
    const float shadowed = sun_shade(in.sun, sqrt(1.0 - facing * facing) / max(facing, 0.2), shading, sunMap, sunSampler);
    const float shade = shading.sun.x > 0.0 ? mix(shading.sun.x, shadowed, smoothstep(-0.3, 0.3, in.facing)) : 0.0;
    float3 lit = in.color;
    if (shading.light.a > 0.0) {
        const float2 uv = in.light.xy;
        const float2 edge = abs(uv * 2.0 - 1.0);
        const float reach = max(edge.x, edge.y);
        if (reach < 1.0) {
            const float4 light = lightsMap.sample(lightsSampler, float2(uv.x, 1.0 - uv.y), level(0.0));
            lit += in.lamp_base * (light.rgb * shading.light.a + shading.light.rgb * light.a) *
                   (1.0 - smoothstep(0.8, 1.0, reach)) * exp(-max(in.light.z, 0.0) / 6.0);
        }
        lit = mix(lit, in.base, drawable.crown.w);
    }
    const float3 color = mix(lit, shading.shadow_color.rgb, shading.occlusion_ground.w * shade);
    return float4(color * props.flags.x, props.flags.x);
}
)";
};

template <>
struct ShaderSource<BuiltIn::ObjectOpaqueShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "ObjectOpaqueShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMainOpaque";

    static const std::array<AttributeInfo, 2> attributes;
    static const std::array<AttributeInfo, 5> instanceAttributes;
    static const std::array<TextureInfo, 3> textures;

    static constexpr auto prelude = ShaderSource<BuiltIn::ObjectShader, gfx::Backend::Type::Metal>::prelude;
    static constexpr auto source = ShaderSource<BuiltIn::ObjectShader, gfx::Backend::Type::Metal>::source;
};

} // namespace shaders
} // namespace mln
