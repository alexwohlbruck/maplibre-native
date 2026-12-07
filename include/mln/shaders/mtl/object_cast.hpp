#pragma once

#include <mln/shaders/object_layer_ubo.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/mtl/shader_program.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::ObjectCastShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "ObjectCastShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 1> attributes;
    static const std::array<AttributeInfo, 3> instanceAttributes;
    static const std::array<TextureInfo, 0> textures;

    static constexpr auto prelude = R"(

enum {
    idObjectCastUBO = drawableReservedUBOCount,
    objectCastUBOCount
};

struct alignas(16) ObjectCastUBO {
    /* 0 */ float4x4 matrix;
    /* 64 */
};
static_assert(sizeof(ObjectCastUBO) == 4 * 16, "wrong size");

)";

    static constexpr auto source = R"(

struct VertexStage {
    float3 position [[attribute(0)]];
    float3 offset [[attribute(2)]];
    float4 shape [[attribute(3)]];
    float2 slope [[attribute(5)]];
};

struct FragmentStage {
    float4 position [[position, invariant]];
};

vertex FragmentStage vertexMain(thread const VertexStage vertx [[stage_in]],
                                device const ObjectCastUBO& cast [[buffer(idObjectCastUBO)]]) {
    const float c = cos(vertx.shape.z);
    const float s = sin(vertx.shape.z);
    float3 p = float3(vertx.position.x * vertx.shape.w, -vertx.position.z, vertx.position.y);
    p = float3(p.x * c - p.y * s, p.x * s + p.y * c, p.z);
    const float2 across = p.xy * vertx.shape.y;
    const float3 world = vertx.offset + float3(across, p.z * vertx.shape.x + dot(vertx.slope, across));
    return {.position = cast.matrix * float4(world, 1.0)};
}

fragment float4 fragmentMain(FragmentStage in [[stage_in]]) {
    return float4(1.0);
}
)";
};

} // namespace shaders
} // namespace mln
