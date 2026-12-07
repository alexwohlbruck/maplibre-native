#include <mln/shaders/mtl/fill_extrusion.hpp>
#include <mln/shaders/shader_defines.hpp>

namespace mln {
namespace shaders {

//
// Fill extrusion

using FillExtrusionShaderSource = ShaderSource<BuiltIn::FillExtrusionShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 9> FillExtrusionShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Short2, fillExtrusionUBOCount + 0, idFillExtrusionPosVertexAttribute},
    AttributeInfo{1, gfx::AttributeDataType::UShort2, fillExtrusionUBOCount + 0, idFillExtrusionDecimalsEdAttribute},

    // Data driven
    AttributeInfo{2, gfx::AttributeDataType::Float4, fillExtrusionUBOCount + 1, idFillExtrusionColorVertexAttribute},
    AttributeInfo{3, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 1, idFillExtrusionBaseVertexAttribute},
    AttributeInfo{4, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 1, idFillExtrusionHeightVertexAttribute},

    // The lowest and highest ground under the polygon, in a buffer of its own
    AttributeInfo{5, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 2, idFillExtrusionAnchorElevationVertexAttribute},

    // Data driven, for the shading
    AttributeInfo{6, gfx::AttributeDataType::Float4, fillExtrusionUBOCount + 1, idFillExtrusionRoofColorVertexAttribute},
    AttributeInfo{7, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 1, idFillExtrusionFacadeStyleVertexAttribute},
    AttributeInfo{8, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 1, idFillExtrusionFacadeSeedVertexAttribute},
};
// DEM for terrain elevation, sampled in the vertex stage (Metal binds textures to
// both stages), and the shading's maps. The index is the MSL texture/sampler slot.
const std::array<TextureInfo, 4> FillExtrusionShaderSource::textures = {
    TextureInfo{0, idFillExtrusionDEMTexture},
    TextureInfo{1, idFillExtrusionSunShadowTexture},
    TextureInfo{2, idFillExtrusionOcclusionTexture},
    TextureInfo{3, idFillExtrusionLightsTexture},
};

//
// Fill extrusion instanced

using FillExtrusionInstancedShaderSource =
    ShaderSource<BuiltIn::FillExtrusionInstancedShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 1> FillExtrusionInstancedShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Short2, fillExtrusionUBOCount + 0, idFillExtrusionPosVertexAttribute},
};
const std::array<AttributeInfo, 9> FillExtrusionInstancedShaderSource::instanceAttributes = {
    AttributeInfo{1, gfx::AttributeDataType::Short2, fillExtrusionUBOCount + 1, idFillExtrusionOutlinePosAttribute},
    AttributeInfo{2, gfx::AttributeDataType::UShort2, fillExtrusionUBOCount + 1, idFillExtrusionDecimalsEdAttribute},

    // Data driven
    AttributeInfo{3, gfx::AttributeDataType::Float4, fillExtrusionUBOCount + 2, idFillExtrusionColorVertexAttribute},
    AttributeInfo{4, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 2, idFillExtrusionBaseVertexAttribute},
    AttributeInfo{5, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 2, idFillExtrusionHeightVertexAttribute},
    AttributeInfo{6, gfx::AttributeDataType::Float4, fillExtrusionUBOCount + 2, idFillExtrusionRoofColorVertexAttribute},
    AttributeInfo{7, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 2, idFillExtrusionFacadeStyleVertexAttribute},
    AttributeInfo{8, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 2, idFillExtrusionFacadeSeedVertexAttribute},

    // The lowest and highest ground under the polygon
    AttributeInfo{9, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 3, idFillExtrusionAnchorElevationVertexAttribute},
};
const std::array<TextureInfo, 4> FillExtrusionInstancedShaderSource::textures = {
    TextureInfo{0, idFillExtrusionDEMTexture},
    TextureInfo{1, idFillExtrusionSunShadowTexture},
    TextureInfo{2, idFillExtrusionOcclusionTexture},
    TextureInfo{3, idFillExtrusionLightsTexture},
};

//
// Fill extrusion pattern

using FillExtrusionPatternShaderSource = ShaderSource<BuiltIn::FillExtrusionPatternShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 7> FillExtrusionPatternShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Short2, fillExtrusionUBOCount + 0, idFillExtrusionPosVertexAttribute},
    AttributeInfo{1, gfx::AttributeDataType::UShort2, fillExtrusionUBOCount + 0, idFillExtrusionDecimalsEdAttribute},

    // Data driven
    AttributeInfo{2, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 1, idFillExtrusionBaseVertexAttribute},
    AttributeInfo{3, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 1, idFillExtrusionHeightVertexAttribute},
    AttributeInfo{
        4, gfx::AttributeDataType::UShort4, fillExtrusionUBOCount + 1, idFillExtrusionPatternFromVertexAttribute},
    AttributeInfo{
        5, gfx::AttributeDataType::UShort4, fillExtrusionUBOCount + 1, idFillExtrusionPatternToVertexAttribute},

    // The lowest and highest ground under the polygon, in a buffer of its own
    AttributeInfo{6, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 2, idFillExtrusionAnchorElevationVertexAttribute},
};
// The image is sampled in the fragment stage, the DEM in the vertex stage; Metal binds both
// textures to both stages, so they need different slots.
const std::array<TextureInfo, 2> FillExtrusionPatternShaderSource::textures = {
    TextureInfo{0, idFillExtrusionImageTexture},
    TextureInfo{1, idFillExtrusionDEMTexture},
};

//
// Fill extrusion pattern instanced

using FillExtrusionPatternInstancedShaderSource =
    ShaderSource<BuiltIn::FillExtrusionPatternInstancedShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 1> FillExtrusionPatternInstancedShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Short2, fillExtrusionUBOCount + 0, idFillExtrusionPosVertexAttribute},
};
const std::array<AttributeInfo, 7> FillExtrusionPatternInstancedShaderSource::instanceAttributes = {
    AttributeInfo{1, gfx::AttributeDataType::Short2, fillExtrusionUBOCount + 1, idFillExtrusionOutlinePosAttribute},
    AttributeInfo{2, gfx::AttributeDataType::UShort2, fillExtrusionUBOCount + 1, idFillExtrusionDecimalsEdAttribute},

    // Data driven
    AttributeInfo{3, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 2, idFillExtrusionBaseVertexAttribute},
    AttributeInfo{4, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 2, idFillExtrusionHeightVertexAttribute},
    AttributeInfo{
        5, gfx::AttributeDataType::UShort4, fillExtrusionUBOCount + 2, idFillExtrusionPatternFromVertexAttribute},
    AttributeInfo{
        6, gfx::AttributeDataType::UShort4, fillExtrusionUBOCount + 2, idFillExtrusionPatternToVertexAttribute},

    // The lowest and highest ground under the polygon
    AttributeInfo{7, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 3, idFillExtrusionAnchorElevationVertexAttribute},
};
const std::array<TextureInfo, 2> FillExtrusionPatternInstancedShaderSource::textures = {
    TextureInfo{0, idFillExtrusionImageTexture},
    TextureInfo{1, idFillExtrusionDEMTexture},
};

} // namespace shaders
} // namespace mln
