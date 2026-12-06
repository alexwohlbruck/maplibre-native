#pragma once

#include <mln/shaders/tunnel_layer_ubo.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/mtl/shader_program.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::TunnelShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "TunnelShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 3> attributes;
    static constexpr std::array<AttributeInfo, 0> instanceAttributes{};
    static constexpr std::array<TextureInfo, 0> textures{};

    static constexpr auto prelude = R"(

enum {
    idTunnelDrawableUBO = drawableReservedUBOCount,
    tunnelUBOCount
};

struct alignas(16) TunnelDrawableUBO {
    /*  0 */ float4x4 matrix;
    /* 64 */ float4 light;
    /* 80 */
};
static_assert(sizeof(TunnelDrawableUBO) == 5 * 16, "wrong size");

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
    };
}

half4 fragment fragmentMain(FragmentStage in [[stage_in]]) {
    return half4(float4(in.color, 1.0));
}
)";
};

} // namespace shaders
} // namespace mln
