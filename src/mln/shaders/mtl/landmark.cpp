#include <mln/shaders/mtl/landmark.hpp>

namespace mln {
namespace shaders {

namespace {
const std::array<AttributeInfo, 5> landmarkAttributes = {
    AttributeInfo{0, gfx::AttributeDataType::Float3, landmarkUBOCount + 0, idLandmarkPositionVertexAttribute},
    AttributeInfo{1, gfx::AttributeDataType::Float3, landmarkUBOCount + 0, idLandmarkNormalVertexAttribute},
    AttributeInfo{2, gfx::AttributeDataType::Float2, landmarkUBOCount + 0, idLandmarkUVVertexAttribute},
    AttributeInfo{3, gfx::AttributeDataType::Float, landmarkUBOCount + 0, idLandmarkMaterialVertexAttribute},
    AttributeInfo{4, gfx::AttributeDataType::Float, landmarkUBOCount + 0, idLandmarkFloodlightVertexAttribute},
};
} // namespace

using LandmarkShaderSource = ShaderSource<BuiltIn::LandmarkShader, gfx::Backend::Type::Metal>;
const std::array<AttributeInfo, 5> LandmarkShaderSource::attributes = landmarkAttributes;
const std::array<AttributeInfo, 0> LandmarkShaderSource::instanceAttributes = {};
const std::array<TextureInfo, 3> LandmarkShaderSource::textures = {
    TextureInfo{0, idLandmarkMaskTexture},
    TextureInfo{1, idLandmarkSunShadowTexture},
    TextureInfo{2, idLandmarkLightsTexture},
};

using LandmarkCastShaderSource = ShaderSource<BuiltIn::LandmarkCastShader, gfx::Backend::Type::Metal>;
const std::array<AttributeInfo, 5> LandmarkCastShaderSource::attributes = landmarkAttributes;
const std::array<AttributeInfo, 0> LandmarkCastShaderSource::instanceAttributes = {};
const std::array<TextureInfo, 1> LandmarkCastShaderSource::textures = {
    TextureInfo{0, idLandmarkMaskTexture},
};

using LandmarkGlowShaderSource = ShaderSource<BuiltIn::LandmarkGlowShader, gfx::Backend::Type::Metal>;
const std::array<AttributeInfo, 1> LandmarkGlowShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Float2, landmarkGlowUBOCount + 0, idLandmarkCornerVertexAttribute},
};
const std::array<AttributeInfo, 5> LandmarkGlowShaderSource::instanceAttributes = {
    AttributeInfo{1, gfx::AttributeDataType::Float3, landmarkGlowUBOCount + 1, idLandmarkCentreInstanceAttribute},
    AttributeInfo{2, gfx::AttributeDataType::Float3, landmarkGlowUBOCount + 1, idLandmarkUInstanceAttribute},
    AttributeInfo{3, gfx::AttributeDataType::Float3, landmarkGlowUBOCount + 1, idLandmarkVInstanceAttribute},
    AttributeInfo{4, gfx::AttributeDataType::Float4, landmarkGlowUBOCount + 1, idLandmarkGlowInstanceAttribute},
    AttributeInfo{5, gfx::AttributeDataType::Float2, landmarkGlowUBOCount + 1, idLandmarkKindInstanceAttribute},
};
const std::array<TextureInfo, 0> LandmarkGlowShaderSource::textures = {};

} // namespace shaders
} // namespace mln
