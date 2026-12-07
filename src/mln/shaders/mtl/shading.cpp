#include <mln/shaders/mtl/shading.hpp>
#include <mln/shaders/shader_defines.hpp>

namespace mln {
namespace shaders {

using ShadingCastShaderSource = ShaderSource<BuiltIn::ShadingCastShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 7> ShadingCastShaderSource::attributes = {
    // The extrusion bucket's interleaved layout vertex
    AttributeInfo{0, gfx::AttributeDataType::Short2, shadingCastUBOCount + 0, idShadingCastPosVertexAttribute},
    AttributeInfo{1, gfx::AttributeDataType::UShort2, shadingCastUBOCount + 0, idShadingCastDecimalsEdAttribute},
    AttributeInfo{2, gfx::AttributeDataType::Float2, shadingCastUBOCount + 2, idShadingCastAnchorElevationVertexAttribute},

    // Data driven
    AttributeInfo{3, gfx::AttributeDataType::Float2, shadingCastUBOCount + 1, idShadingCastBaseVertexAttribute},
    AttributeInfo{4, gfx::AttributeDataType::Float2, shadingCastUBOCount + 1, idShadingCastHeightVertexAttribute},
    AttributeInfo{5, gfx::AttributeDataType::Float2, shadingCastUBOCount + 1, idShadingCastFacadeStyleVertexAttribute},
    AttributeInfo{6, gfx::AttributeDataType::Float2, shadingCastUBOCount + 1, idShadingCastFacadeSeedVertexAttribute},
};
const std::array<TextureInfo, 1> ShadingCastShaderSource::textures = {
    TextureInfo{0, idShadingCastDEMTexture},
};

using ShadingCastInstancedShaderSource = ShaderSource<BuiltIn::ShadingCastInstancedShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 1> ShadingCastInstancedShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Short2, shadingCastUBOCount + 0, idShadingCastPosVertexAttribute},
};
const std::array<AttributeInfo, 7> ShadingCastInstancedShaderSource::instanceAttributes = {
    AttributeInfo{1, gfx::AttributeDataType::Short2, shadingCastUBOCount + 1, idShadingCastOutlinePosAttribute},
    AttributeInfo{2, gfx::AttributeDataType::UShort2, shadingCastUBOCount + 1, idShadingCastDecimalsEdAttribute},

    // Data driven
    AttributeInfo{3, gfx::AttributeDataType::Float2, shadingCastUBOCount + 2, idShadingCastBaseVertexAttribute},
    AttributeInfo{4, gfx::AttributeDataType::Float2, shadingCastUBOCount + 2, idShadingCastHeightVertexAttribute},
    AttributeInfo{5, gfx::AttributeDataType::Float2, shadingCastUBOCount + 2, idShadingCastFacadeStyleVertexAttribute},
    AttributeInfo{6, gfx::AttributeDataType::Float2, shadingCastUBOCount + 2, idShadingCastFacadeSeedVertexAttribute},

    // The lowest and highest ground under the polygon
    AttributeInfo{7, gfx::AttributeDataType::Float2, shadingCastUBOCount + 3, idShadingCastAnchorElevationVertexAttribute},
};
const std::array<TextureInfo, 1> ShadingCastInstancedShaderSource::textures = {
    TextureInfo{0, idShadingCastDEMTexture},
};

using ShadingBlurShaderSource = ShaderSource<BuiltIn::ShadingBlurShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 1> ShadingBlurShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Short2, shadingBlurUBOCount + 0, idShadingQuadPosVertexAttribute},
};
const std::array<TextureInfo, 1> ShadingBlurShaderSource::textures = {
    TextureInfo{0, idShadingBlurImageTexture},
};

using ShadingGroundShaderSource = ShaderSource<BuiltIn::ShadingGroundShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 1> ShadingGroundShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Short2, shadingGroundUBOCount + 0, idShadingQuadPosVertexAttribute},
};
const std::array<TextureInfo, 3> ShadingGroundShaderSource::textures = {
    TextureInfo{0, idShadingGroundSunShadowTexture},
    TextureInfo{1, idShadingGroundOcclusionTexture},
    TextureInfo{2, idShadingGroundLightsTexture},
};

using LightPoolShaderSource = ShaderSource<BuiltIn::LightPoolShader, gfx::Backend::Type::Metal>;
const std::array<AttributeInfo, 1> LightPoolShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Float2, lightPoolUBOCount + 0, idLightPoolCornerVertexAttribute},
};
const std::array<AttributeInfo, 2> LightPoolShaderSource::instanceAttributes = {
    AttributeInfo{1, gfx::AttributeDataType::Float4, lightPoolUBOCount + 1, idLightPoolPoolInstanceAttribute},
    AttributeInfo{2, gfx::AttributeDataType::Float3, lightPoolUBOCount + 1, idLightPoolColorInstanceAttribute},
};

} // namespace shaders
} // namespace mln
