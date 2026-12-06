#pragma once

#include <mln/shaders/deck_layer_ubo.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/mtl/shader_program.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::DeckShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "DeckShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 6> attributes;
    static constexpr std::array<AttributeInfo, 0> instanceAttributes{};
    static constexpr std::array<TextureInfo, 0> textures{};

    static constexpr auto prelude = R"(

enum {
    idDeckPropsUBO = drawableReservedUBOCount,
    idDeckDrawableUBO,
    deckUBOCount
};

struct alignas(16) DeckPropsUBO {
    /*   0 */ float4 palette[19];
    /* 304 */ float4 light;
    /* 320 */ float4 tiles;
    /* 336 */ float4 view;
    /* 352 */ float4 params;
    /* 368 */
};
static_assert(sizeof(DeckPropsUBO) == 23 * 16, "wrong size");

struct alignas(16) DeckDrawableUBO {
    /*  0 */ float4x4 matrix;
    /* 64 */ float4 eye;
    /* 80 */ float4 flags;
    /* 96 */
};
static_assert(sizeof(DeckDrawableUBO) == 6 * 16, "wrong size");

)";

    static constexpr auto source = R"(

struct VertexStage {
    float3 position [[attribute(0)]];
    char4 normal [[attribute(1)]];
    uchar4 slots [[attribute(2)]];
    float bias [[attribute(3)]];
    float3 spread [[attribute(4)]];
    float lift [[attribute(5)]];
};

struct FragmentStage {
    float4 position [[position, invariant]];
    float4 color;
};

// A route slot behind the travelled distance takes the travelled one, two slots on.
int routeSlot(int slot, int shift) {
    return slot == 15 || slot == 16 ? slot + shift : slot;
}

FragmentStage vertex vertexMain(thread const VertexStage vertx [[stage_in]],
                                device const DeckPropsUBO& props [[buffer(idDeckPropsUBO)]],
                                device const DeckDrawableUBO& drawable [[buffer(idDeckDrawableUBO)]]) {
    const bool lifted = drawable.flags.y > 0.5;
    const float scale = props.params.y;
    const float3 light = props.light.xyz;
    const float3 normal = float3(vertx.normal.xyz) / 127.0;
    const float3 n = normalize(float3(normal.xy, lifted ? normal.z : normal.z / scale));
    const float sun = dot(n, light) * 0.5 + 0.5;
    const float sky = n.z * 0.5 + 0.5;
    const float lit = mix(0.62, 1.0, mix(sun, sky, 0.6));
    const int shift = float(vertx.slots.z) < drawable.flags.x ? 2 : 0;
    const float3 high = props.palette[routeSlot(int(vertx.slots.x), shift)].rgb;
    const float3 low = props.palette[routeSlot(int(vertx.slots.y), shift)].rgb;
    const float slope = mix(1.0 - props.light.w, 1.0, clamp(dot(n, light), 0.0, 1.0));
    const float level = mix(1.0 - props.light.w, 1.0, clamp(light.z, 0.0, 1.0));
    const float relief = clamp(mix(1.0, slope / max(level, 0.05), props.params.z), 0.3, 1.5);
    float hd = props.view.z;
    if (props.tiles.y > 0.0) {
        const float across = length(vertx.position.xy - drawable.eye.xy);
        const float distance = max(length(float2(across, props.tiles.w)), 1e-12);
        hd *= step(props.view.w,
                   props.tiles.x + log2(props.tiles.y / distance) + props.tiles.z * log2(props.tiles.w / distance) * 0.5);
    }
    const float3 color = mix(low, high, hd) * mix(max(lit, n.z), relief, smoothstep(0.85, 0.95, n.z));

    float3 p = float3(vertx.position.xy,
                      lifted ? vertx.position.z + (scale - 1.0) * vertx.lift : vertx.position.z * scale);
    if (vertx.spread.z > 0.0) {
        const float4 c0 = drawable.matrix * float4(p, 1.0);
        const float4 c1 = drawable.matrix * float4(p + float3(vertx.spread.xy, 0.0), 1.0);
        const float px = length((c1.xy / c1.w - c0.xy / c0.w) * props.view.xy * 0.5);
        p.xy += vertx.spread.xy * max(0.0, props.params.x * 0.5 / max(px, 1e-6) - vertx.spread.z);
    }
    if (vertx.bias > 0.0) p += normalize(drawable.eye.xyz - p) * vertx.bias * drawable.eye.w;
    float4 position = clip_z_bias(drawable.matrix * float4(p, 1.0), drawable.flags.z);
    if (drawable.flags.w > 0.5) position.z = position.w;

    return {
        .position = position,
        .color = float4(color * props.params.w, props.params.w),
    };
}

half4 fragment fragmentMain(FragmentStage in [[stage_in]]) {
    return half4(in.color);
}
)";
};

} // namespace shaders
} // namespace mln
