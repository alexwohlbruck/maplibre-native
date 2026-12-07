#include <mln/style/layers/landmark_layer_impl.hpp>

namespace mln {
namespace style {

bool LandmarkLayer::Impl::hasLayoutDifference(const Layer::Impl& other) const {
    assert(other.getTypeInfo() == getTypeInfo());
    const auto& impl = static_cast<const LandmarkLayer::Impl&>(other);
    return filter != impl.filter || visibility != impl.visibility || role != impl.role || sourceLayer != impl.sourceLayer;
}

const LayerTypeInfo* LandmarkLayer::Impl::staticTypeInfo() noexcept {
    const static LayerTypeInfo typeInfo{.type = "parchment-landmarks",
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
