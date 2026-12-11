#pragma once

#include <mln/shaders/sky_ubo.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/mtl/shader_program.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::SkyShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "SkyShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 1> attributes;
    static constexpr std::array<AttributeInfo, 0> instanceAttributes{};
    static constexpr std::array<TextureInfo, 0> textures{};

    static constexpr auto prelude = R"(

enum {
    idSkyDrawableUBO = drawableReservedUBOCount,
    skyUBOCount
};

struct alignas(16) SkyDrawableUBO {
    /*  0 */ float4 sky_color;
    /* 16 */ float4 horizon_color;
    /* 32 */ float4 fog_color;
    /* 48 */ float2 horizon;
    /* 56 */ float2 horizon_normal;
    /* 64 */ float sky_horizon_blend;
    /* 68 */ float framebuffer_height;
    /* 72 */ float pad1;
    /* 76 */ float pad2;
    /* 80 */
};
static_assert(sizeof(SkyDrawableUBO) == 5 * 16, "wrong size");

)";

    // GL JS's sky: above the horizon, its colour turning into the sky's over `sky-horizon-blend`; the fog below it
    static constexpr auto source = R"(

struct VertexStage {
    short2 pos [[attribute(0)]];
};

struct FragmentStage {
    float4 position [[position, invariant]];
};

FragmentStage vertex vertexMain(thread const VertexStage vertx [[stage_in]]) {
    return {.position = float4(float2(vertx.pos), 0.0, 1.0)};
}

half4 fragment fragmentMain(FragmentStage in [[stage_in]],
                            device const SkyDrawableUBO& sky [[buffer(idSkyDrawableUBO)]]) {
    const float blend = dot(in.position.xy - sky.horizon, sky.horizon_normal);
    const float4 color = blend <= 0.0                 ? sky.fog_color
                         : blend < sky.sky_horizon_blend
                             ? mix(sky.sky_color, sky.horizon_color, pow(1.0 - blend / sky.sky_horizon_blend, 2.0))
                             : sky.sky_color;
    return half4(color);
}
)";
};

} // namespace shaders
} // namespace mln
