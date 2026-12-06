#include <mln/style/layers/deck_layer_impl.hpp>

namespace mln {
namespace style {

bool DeckLayer::Impl::hasLayoutDifference(const Layer::Impl& other) const {
    assert(other.getTypeInfo() == getTypeInfo());
    return filter != other.filter || visibility != other.visibility;
}

const LayerTypeInfo* DeckLayer::Impl::staticTypeInfo() noexcept {
    const static LayerTypeInfo typeInfo{.type = "parchment-decks",
                                        .source = LayerTypeInfo::Source::Required,
                                        .pass3d = LayerTypeInfo::Pass3D::Required,
                                        .layout = LayerTypeInfo::Layout::NotRequired,
                                        .fadingTiles = LayerTypeInfo::FadingTiles::NotRequired,
                                        .crossTileIndex = LayerTypeInfo::CrossTileIndex::NotRequired,
                                        .tileKind = LayerTypeInfo::TileKind::Geometry};
    return &typeInfo;
}

} // namespace style
} // namespace mln
