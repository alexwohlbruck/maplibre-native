#include <mln/shaders/mtl/object.hpp>
#include <mln/shaders/mtl/object_cast.hpp>

namespace mln {
namespace shaders {

using ObjectShaderSource = ShaderSource<BuiltIn::ObjectShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 2> ObjectShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Float3, objectUBOCount + 0, idObjectPositionVertexAttribute},
    AttributeInfo{1, gfx::AttributeDataType::Float3, objectUBOCount + 0, idObjectNormalVertexAttribute},
};
const std::array<AttributeInfo, 5> ObjectShaderSource::instanceAttributes = {
    AttributeInfo{2, gfx::AttributeDataType::Float3, objectUBOCount + 1, idObjectOffsetInstanceAttribute},
    AttributeInfo{3, gfx::AttributeDataType::Float4, objectUBOCount + 1, idObjectShapeInstanceAttribute},
    AttributeInfo{4, gfx::AttributeDataType::Float2, objectUBOCount + 1, idObjectLookInstanceAttribute},
    AttributeInfo{5, gfx::AttributeDataType::Float2, objectUBOCount + 1, idObjectSlopeInstanceAttribute},
    AttributeInfo{6, gfx::AttributeDataType::Float2, objectUBOCount + 1, idObjectLifeInstanceAttribute},
};
const std::array<TextureInfo, 3> ObjectShaderSource::textures = {
    TextureInfo{0, idObjectRampsTexture},
    TextureInfo{1, idObjectSunShadowTexture},
    TextureInfo{2, idObjectLightsTexture},
};

using ObjectOpaqueShaderSource = ShaderSource<BuiltIn::ObjectOpaqueShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 2> ObjectOpaqueShaderSource::attributes = ObjectShaderSource::attributes;
const std::array<AttributeInfo, 5> ObjectOpaqueShaderSource::instanceAttributes = ObjectShaderSource::instanceAttributes;
const std::array<TextureInfo, 3> ObjectOpaqueShaderSource::textures = ObjectShaderSource::textures;

using ObjectCastShaderSource = ShaderSource<BuiltIn::ObjectCastShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 1> ObjectCastShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Float3, objectCastUBOCount + 0, idObjectPositionVertexAttribute},
};
const std::array<AttributeInfo, 3> ObjectCastShaderSource::instanceAttributes = {
    AttributeInfo{2, gfx::AttributeDataType::Float3, objectCastUBOCount + 1, idObjectOffsetInstanceAttribute},
    AttributeInfo{3, gfx::AttributeDataType::Float4, objectCastUBOCount + 1, idObjectShapeInstanceAttribute},
    AttributeInfo{5, gfx::AttributeDataType::Float2, objectCastUBOCount + 1, idObjectSlopeInstanceAttribute},
};
const std::array<TextureInfo, 0> ObjectCastShaderSource::textures = {};

} // namespace shaders
} // namespace mln
