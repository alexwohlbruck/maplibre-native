#pragma once

#include <mln/shaders/deck_layer_ubo.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/mtl/shader_program.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::DeckCastShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "DeckCastShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 2> attributes;
    static constexpr std::array<AttributeInfo, 0> instanceAttributes{};
    static constexpr std::array<TextureInfo, 0> textures{};

    static constexpr auto prelude = R"(

enum {
    idDeckCastUBO = drawableReservedUBOCount,
    deckCastUBOCount
};

struct alignas(16) DeckCastUBO {
    /*  0 */ float4x4 matrix;
    /* 64 */ float4 params;
    /* 80 */
};
static_assert(sizeof(DeckCastUBO) == 5 * 16, "wrong size");

)";

    static constexpr auto source = R"(

struct VertexStage {
    float3 position [[attribute(0)]];
    float lift [[attribute(5)]];
};

struct FragmentStage {
    float4 position [[position, invariant]];
};

// A deck where it is drawn, into the sun's depth (the web's `MeshShadow`)
vertex FragmentStage vertexMain(thread const VertexStage vertx [[stage_in]],
                                device const DeckCastUBO& cast [[buffer(idDeckCastUBO)]]) {
    const bool lifted = cast.params.y > 0.5;
    const float scale = cast.params.x;
    const float z = lifted ? vertx.position.z + (scale - 1.0) * vertx.lift : vertx.position.z * scale;
    return {.position = cast.matrix * float4(vertx.position.xy, z, 1.0)};
}

fragment float4 fragmentMain(FragmentStage in [[stage_in]]) {
    return float4(1.0);
}
)";
};

} // namespace shaders
} // namespace mln
