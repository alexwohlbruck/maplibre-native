#pragma once

#include <mln/shaders/vehicle_puck_ubo.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/mtl/shader_program.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::VehiclePuckShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "VehiclePuckShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 4> attributes;
    static constexpr std::array<AttributeInfo, 0> instanceAttributes{};
    static constexpr std::array<TextureInfo, 0> textures{};

    static constexpr auto prelude = R"(

enum {
    idVehiclePuckDrawableUBO = drawableReservedUBOCount,
    vehiclePuckUBOCount
};

struct alignas(16) VehiclePuckDrawableUBO {
    /*   0 */ float4x4 matrix;
    /*  64 */ float4 frame;
    /*  80 */ float4 paint;
    /*  96 */ float4 light;
    /* 112 */ float4 size;
    /* 128 */
};
static_assert(sizeof(VehiclePuckDrawableUBO) == 8 * 16, "wrong size");

)";

    // vehicle_puck.vertex.glsl and .fragment.glsl
    static constexpr auto source = R"(

struct VertexStage {
    float3 position [[attribute(0)]];
    float3 normal [[attribute(1)]];
    float3 color [[attribute(2)]];
    float paint [[attribute(3)]];
};

struct FragmentStage {
    float4 position [[position, invariant]];
    float3 color;
    float2 uv;
};

FragmentStage vertex vertexMain(thread const VertexStage vertx [[stage_in]],
                                device const VehiclePuckDrawableUBO& puck [[buffer(idVehiclePuckDrawableUBO)]]) {
    const float c = puck.frame.x;
    const float s = puck.frame.y;
    const float k = puck.frame.z;
    if (puck.frame.w > 0.5) {
        const float2 p = vertx.position.xy * puck.size.xy;
        const float4 position = puck.matrix * float4((p.x * c + p.y * s) * k, (p.x * s - p.y * c) * k, 0.0, 1.0);
        return {.position = position, .color = float3(0.0), .uv = vertx.position.xy};
    }
    const float3 p = vertx.position;
    const float3 n = float3(vertx.normal.x * c + vertx.normal.y * s, -vertx.normal.x * s + vertx.normal.y * c, vertx.normal.z);
    const float sun = dot(n, puck.light.xyz) * 0.5 + 0.5;
    const float sky = n.z * 0.5 + 0.5;
    const float3 base = mix(vertx.color, puck.paint.xyz, vertx.paint);
    const float4 position = puck.matrix * float4((p.x * c + p.y * s) * k, (p.x * s - p.y * c) * k, p.z * k, 1.0);
    return {.position = position, .color = base * mix(0.5, 1.0, mix(sun, sky, 0.45)), .uv = float2(0.0)};
}

half4 fragment fragmentMain(FragmentStage in [[stage_in]],
                            device const VehiclePuckDrawableUBO& puck [[buffer(idVehiclePuckDrawableUBO)]]) {
    if (puck.frame.w > 0.5) {
        const float a = 0.34 * (1.0 - smoothstep(0.45, 1.0, length(in.uv)));
        return half4(0.0, 0.0, 0.0, a);
    }
    return half4(float4(pow(in.color, float3(1.0 / 2.2)), 1.0));
}
)";
};

} // namespace shaders
} // namespace mln
