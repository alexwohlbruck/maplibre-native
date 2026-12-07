#include <mln/shaders/mtl/globe_sky.hpp>
#include <mln/shaders/shader_defines.hpp>

namespace mln {
namespace shaders {

using GlobeSkyShaderSource = ShaderSource<BuiltIn::GlobeSkyShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 1> GlobeSkyShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Short2, globeSkyUBOCount + 0, idGlobeSkyPosVertexAttribute},
};
const std::array<TextureInfo, 6> GlobeSkyShaderSource::textures = {
    TextureInfo{0, idGlobeSkyNightLightsTexture},
    TextureInfo{1, idGlobeSkyMilkyWayTexture},
    TextureInfo{2, idGlobeSkyTransmittanceTexture},
    TextureInfo{3, idGlobeSkyCloudsTexture},
    TextureInfo{4, idGlobeSkyOceanTexture},
    TextureInfo{5, idGlobeSkyMoonTexture},
};

} // namespace shaders
} // namespace mln
