#include <mln/style/layers/mesh3d_layer_impl.hpp>

namespace mln {
namespace style {

const LayerTypeInfo* Mesh3DLayer::Impl::staticTypeInfo() noexcept {
    const static LayerTypeInfo typeInfo{.type = "mesh-3d",
                                        .source = LayerTypeInfo::Source::Required,
                                        .pass3d = LayerTypeInfo::Pass3D::Required,
                                        .layout = LayerTypeInfo::Layout::NotRequired,
                                        .fadingTiles = LayerTypeInfo::FadingTiles::NotRequired,
                                        .crossTileIndex = LayerTypeInfo::CrossTileIndex::NotRequired,
                                        .tileKind = LayerTypeInfo::TileKind::NotRequired};
    return &typeInfo;
}

} // namespace style
} // namespace mln
