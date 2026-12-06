#include <mln/shaders/mtl/line.hpp>
#include <mln/shaders/shader_defines.hpp>

namespace mln {
namespace shaders {

//
// Line

using LineShaderSource = ShaderSource<BuiltIn::LineShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 11> LineShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Short2, lineUBOCount + 0, idLinePosNormalVertexAttribute},
    AttributeInfo{1, gfx::AttributeDataType::UByte4, lineUBOCount + 0, idLineDataVertexAttribute},

    // Data driven
    AttributeInfo{2, gfx::AttributeDataType::Float4, lineUBOCount + 1, idLineColorVertexAttribute},
    AttributeInfo{3, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineBlurVertexAttribute},
    AttributeInfo{4, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineOpacityVertexAttribute},
    AttributeInfo{5, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineGapWidthVertexAttribute},
    AttributeInfo{6, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineOffsetVertexAttribute},
    AttributeInfo{7, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineWidthVertexAttribute},

    // Line offset
    AttributeInfo{8, gfx::AttributeDataType::Byte2, lineUBOCount + 0, idLineOffsetNormalVertexAttribute},
    AttributeInfo{9, gfx::AttributeDataType::Float, lineUBOCount + 2, idLineVariableOffsetVertexAttribute},

    // Line elevation
    AttributeInfo{10, gfx::AttributeDataType::Float4, lineUBOCount + 3, idLineElevationVertexAttribute},
};
const std::array<TextureInfo, 1> LineShaderSource::textures = {
    TextureInfo{0, idLineDEMTexture},
};

//
// Line gradient

using LineGradientShaderSource = ShaderSource<BuiltIn::LineGradientShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 9> LineGradientShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Short2, lineUBOCount + 0, idLinePosNormalVertexAttribute},
    AttributeInfo{1, gfx::AttributeDataType::UByte4, lineUBOCount + 0, idLineDataVertexAttribute},

    // Data driven
    AttributeInfo{2, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineBlurVertexAttribute},
    AttributeInfo{3, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineOpacityVertexAttribute},
    AttributeInfo{4, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineGapWidthVertexAttribute},
    AttributeInfo{5, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineOffsetVertexAttribute},
    AttributeInfo{6, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineWidthVertexAttribute},

    // Line offset
    AttributeInfo{7, gfx::AttributeDataType::Byte2, lineUBOCount + 0, idLineOffsetNormalVertexAttribute},

    // Line elevation
    AttributeInfo{8, gfx::AttributeDataType::Float4, lineUBOCount + 3, idLineElevationVertexAttribute},
};
const std::array<TextureInfo, 2> LineGradientShaderSource::textures = {
    TextureInfo{0, idLineImageTexture},
    TextureInfo{1, idLineDEMTexture},
};

//
// Line pattern

using LinePatternShaderSource = ShaderSource<BuiltIn::LinePatternShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 11> LinePatternShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Short2, lineUBOCount + 0, idLinePosNormalVertexAttribute},
    AttributeInfo{1, gfx::AttributeDataType::UByte4, lineUBOCount + 0, idLineDataVertexAttribute},

    // Data driven
    AttributeInfo{2, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineBlurVertexAttribute},
    AttributeInfo{3, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineOpacityVertexAttribute},
    AttributeInfo{4, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineGapWidthVertexAttribute},
    AttributeInfo{5, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineOffsetVertexAttribute},
    AttributeInfo{6, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineWidthVertexAttribute},
    AttributeInfo{7, gfx::AttributeDataType::UShort4, lineUBOCount + 1, idLinePatternFromVertexAttribute},
    AttributeInfo{8, gfx::AttributeDataType::UShort4, lineUBOCount + 1, idLinePatternToVertexAttribute},

    // Line offset
    AttributeInfo{9, gfx::AttributeDataType::Byte2, lineUBOCount + 0, idLineOffsetNormalVertexAttribute},

    // Line elevation
    AttributeInfo{10, gfx::AttributeDataType::Float4, lineUBOCount + 3, idLineElevationVertexAttribute},
};
const std::array<TextureInfo, 2> LinePatternShaderSource::textures = {
    TextureInfo{0, idLineImageTexture},
    TextureInfo{1, idLineDEMTexture},
};

//
// Line SDF

using LineSDFShaderSource = ShaderSource<BuiltIn::LineSDFShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 12> LineSDFShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Short2, lineUBOCount + 0, idLinePosNormalVertexAttribute},
    AttributeInfo{1, gfx::AttributeDataType::UByte4, lineUBOCount + 0, idLineDataVertexAttribute},

    // Data driven
    AttributeInfo{2, gfx::AttributeDataType::Float4, lineUBOCount + 1, idLineColorVertexAttribute},
    AttributeInfo{3, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineBlurVertexAttribute},
    AttributeInfo{4, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineOpacityVertexAttribute},
    AttributeInfo{5, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineGapWidthVertexAttribute},
    AttributeInfo{6, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineOffsetVertexAttribute},
    AttributeInfo{7, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineWidthVertexAttribute},
    AttributeInfo{8, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineFloorWidthVertexAttribute},

    // Line offset
    AttributeInfo{9, gfx::AttributeDataType::Byte2, lineUBOCount + 0, idLineOffsetNormalVertexAttribute},
    AttributeInfo{10, gfx::AttributeDataType::Float, lineUBOCount + 2, idLineOffsetDistanceVertexAttribute},

    // Line elevation
    AttributeInfo{11, gfx::AttributeDataType::Float4, lineUBOCount + 3, idLineElevationVertexAttribute},
};
const std::array<TextureInfo, 2> LineSDFShaderSource::textures = {
    TextureInfo{0, idLineImageTexture},
    TextureInfo{1, idLineDEMTexture},
};

//
// Line gradient SDF

using LineGradientSDFShaderSource = ShaderSource<BuiltIn::LineGradientSDFShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 11> LineGradientSDFShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Short2, lineUBOCount + 0, idLinePosNormalVertexAttribute},
    AttributeInfo{1, gfx::AttributeDataType::UByte4, lineUBOCount + 0, idLineDataVertexAttribute},

    // Data driven
    AttributeInfo{2, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineBlurVertexAttribute},
    AttributeInfo{3, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineOpacityVertexAttribute},
    AttributeInfo{4, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineGapWidthVertexAttribute},
    AttributeInfo{5, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineOffsetVertexAttribute},
    AttributeInfo{6, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineWidthVertexAttribute},
    AttributeInfo{7, gfx::AttributeDataType::Float2, lineUBOCount + 1, idLineFloorWidthVertexAttribute},

    // Line offset
    AttributeInfo{8, gfx::AttributeDataType::Byte2, lineUBOCount + 0, idLineOffsetNormalVertexAttribute},
    AttributeInfo{9, gfx::AttributeDataType::Float, lineUBOCount + 2, idLineOffsetDistanceVertexAttribute},

    // Line elevation
    AttributeInfo{10, gfx::AttributeDataType::Float4, lineUBOCount + 3, idLineElevationVertexAttribute},
};
const std::array<TextureInfo, 3> LineGradientSDFShaderSource::textures = {
    TextureInfo{0, idLineImageTexture},
    TextureInfo{1, idLineDashTexture},
    TextureInfo{2, idLineDEMTexture},
};

} // namespace shaders
} // namespace mln
