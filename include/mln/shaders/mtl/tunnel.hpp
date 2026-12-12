#pragma once

#include <mln/shaders/tunnel_layer_ubo.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/mtl/shader_program.hpp>
#include <mln/shaders/mtl/shading.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::TunnelShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "TunnelShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 3> attributes;
    static constexpr std::array<AttributeInfo, 0> instanceAttributes{};
    static const std::array<TextureInfo, 1> textures;

    static constexpr auto prelude = MLN_SHADING_MSL_PRELUDE R"(

enum {
    idTunnelDrawableUBO = drawableReservedUBOCount,
    idTunnelShadingUBO,
    tunnelUBOCount
};

struct alignas(16) TunnelDrawableUBO {
    /*  0 */ float4x4 matrix;
    /* 64 */ float4 light;
    /* 80 */ float4x4 sun_light;
    /* 144 */
};
static_assert(sizeof(TunnelDrawableUBO) == 9 * 16, "wrong size");

)";

    static constexpr auto source = R"(

struct VertexStage {
    float3 position [[attribute(0)]];
    float3 normal [[attribute(1)]];
    float3 color [[attribute(2)]];
};

struct FragmentStage {
    float4 position [[position, invariant]];
    float3 color;
    float4 sun;
    float slope;
};

FragmentStage vertex vertexMain(thread const VertexStage vertx [[stage_in]],
                                device const TunnelDrawableUBO& drawable [[buffer(idTunnelDrawableUBO)]]) {
    const float3 n = normalize(vertx.normal);
    const float sun = dot(n, drawable.light.xyz) * 0.5 + 0.5;
    const float sky = n.z * 0.5 + 0.5;
    const float lit = mix(0.62, 1.0, mix(sun, sky, 0.6));
    return {
        .position = drawable.matrix * float4(vertx.position, 1.0),
        .color = vertx.color * mix(max(lit, n.z), 1.0, smoothstep(0.85, 0.95, n.z)),
        .sun = drawable.sun_light * float4(vertx.position, 1.0),
        .slope = sqrt(max(0.0, 1.0 - n.z * n.z)) / max(abs(n.z), 0.2),
    };
}

// In the sun's shadow a wall takes the tint the ground beside it does, as the decks do
half4 fragment fragmentMain(FragmentStage in [[stage_in]],
                            device const ShadingUBO& shading [[buffer(idTunnelShadingUBO)]],
                            depth2d<float, access::sample> sunMap [[texture(0)]],
                            sampler sunSampler [[sampler(0)]]) {
    const float shadow = shading.occlusion_ground.w * sun_shade(in.sun, in.slope, shading, sunMap, sunSampler);
    return half4(float4(in.color * (1.0 - shadow) + shading.shadow_color.rgb * shadow, 1.0));
}
)";
};

} // namespace shaders
} // namespace mln
