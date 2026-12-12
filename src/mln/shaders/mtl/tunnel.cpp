#include <mln/shaders/mtl/tunnel.hpp>
#include <mln/shaders/shader_defines.hpp>

namespace mln {
namespace shaders {

using TunnelShaderSource = ShaderSource<BuiltIn::TunnelShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 3> TunnelShaderSource::attributes = {
    // Interleaved in one buffer
    AttributeInfo{0, gfx::AttributeDataType::Float3, tunnelUBOCount + 0, idTunnelPosVertexAttribute},
    AttributeInfo{1, gfx::AttributeDataType::Float3, tunnelUBOCount + 0, idTunnelNormalVertexAttribute},
    AttributeInfo{2, gfx::AttributeDataType::Float3, tunnelUBOCount + 0, idTunnelColorVertexAttribute},
};
const std::array<TextureInfo, 1> TunnelShaderSource::textures = {
    TextureInfo{0, idTunnelSunShadowTexture},
};

} // namespace shaders
} // namespace mln
