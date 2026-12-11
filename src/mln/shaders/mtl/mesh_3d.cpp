#include <mln/shaders/mtl/mesh_3d.hpp>
#include <mln/shaders/shader_defines.hpp>

namespace mln {
namespace shaders {

using Mesh3DShaderSource = ShaderSource<BuiltIn::Mesh3DShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 2> Mesh3DShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Float3, mesh3dUBOCount + 0, idMesh3DPositionVertexAttribute},
    AttributeInfo{1, gfx::AttributeDataType::Float2, mesh3dUBOCount + 0, idMesh3DUVVertexAttribute},
};
const std::array<TextureInfo, 1> Mesh3DShaderSource::textures = {
    TextureInfo{0, idMesh3DImageTexture},
};

} // namespace shaders
} // namespace mln
