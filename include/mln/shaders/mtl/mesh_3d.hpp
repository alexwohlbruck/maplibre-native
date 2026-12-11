#pragma once

#include <mln/shaders/mesh3d_layer_ubo.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/mtl/shader_program.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::Mesh3DShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "Mesh3DShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 2> attributes;
    static constexpr std::array<AttributeInfo, 0> instanceAttributes{};
    static const std::array<TextureInfo, 1> textures;

    static constexpr auto prelude = R"(

enum {
    idMesh3DDrawableUBO = drawableReservedUBOCount,
    mesh3dUBOCount
};

struct alignas(16) Mesh3DDrawableUBO {
    /*  0 */ float4x4 matrix;
    /* 64 */ float4 color;
    /* 80 */ float4 params;
    /* 96 */
};
static_assert(sizeof(Mesh3DDrawableUBO) == 6 * 16, "wrong size");

)";

    // mesh_3d.vertex.glsl and .fragment.glsl
    static constexpr auto source = R"(

struct VertexStage {
    float3 position [[attribute(0)]];
    float2 uv [[attribute(1)]];
};

struct FragmentStage {
    float4 position [[position, invariant]];
    float2 uv;
};

FragmentStage vertex vertexMain(thread const VertexStage vertx [[stage_in]],
                                device const Mesh3DDrawableUBO& mesh [[buffer(idMesh3DDrawableUBO)]]) {
    const float4 position = mesh.params.x > 0.5 ? float4(vertx.position.xy, 0.0, 1.0)
                                                : mesh.matrix * float4(vertx.position, 1.0);
    return {.position = position, .uv = vertx.uv};
}

half4 fragment fragmentMain(FragmentStage in [[stage_in]],
                            device const Mesh3DDrawableUBO& mesh [[buffer(idMesh3DDrawableUBO)]],
                            texture2d<float, access::sample> image [[texture(0)]],
                            sampler imageSampler [[sampler(0)]]) {
    return half4(float4(image.sample(imageSampler, in.uv).rgb * mesh.color.rgb, 1.0));
}
)";
};

} // namespace shaders
} // namespace mln
