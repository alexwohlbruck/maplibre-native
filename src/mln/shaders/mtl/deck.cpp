#include <mln/shaders/mtl/deck.hpp>

namespace mln {
namespace shaders {

using DeckShaderSource = ShaderSource<BuiltIn::DeckShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 7> DeckShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Float3, deckUBOCount, idDeckPositionVertexAttribute},
    AttributeInfo{1, gfx::AttributeDataType::Byte4, deckUBOCount, idDeckNormalVertexAttribute},
    AttributeInfo{2, gfx::AttributeDataType::UByte4, deckUBOCount, idDeckSlotsVertexAttribute},
    AttributeInfo{3, gfx::AttributeDataType::Float, deckUBOCount, idDeckBiasVertexAttribute},
    AttributeInfo{4, gfx::AttributeDataType::Float3, deckUBOCount, idDeckSpreadVertexAttribute},
    AttributeInfo{5, gfx::AttributeDataType::Float, deckUBOCount, idDeckLiftVertexAttribute},
    AttributeInfo{6, gfx::AttributeDataType::Float, deckUBOCount, idDeckAlongVertexAttribute},
};

} // namespace shaders
} // namespace mln
