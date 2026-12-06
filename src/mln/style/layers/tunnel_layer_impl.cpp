#include <mln/style/layers/tunnel_layer_impl.hpp>

#include <mln/style/conversion_impl.hpp>
#include <mln/style/layer_observer.hpp>

namespace mln {
namespace style {

bool TunnelLayerImpl::hasLayoutDifference(const Layer::Impl& other) const {
    assert(other.getTypeInfo() == getTypeInfo());
    return filter != other.filter || visibility != other.visibility;
}

const LayerTypeInfo* TunnelLayerImpl::staticTypeInfo() noexcept {
    const static LayerTypeInfo typeInfo{.type = "parchment-tunnels",
                                        .source = LayerTypeInfo::Source::Required,
                                        .pass3d = LayerTypeInfo::Pass3D::Required,
                                        .layout = LayerTypeInfo::Layout::NotRequired,
                                        .fadingTiles = LayerTypeInfo::FadingTiles::NotRequired,
                                        .crossTileIndex = LayerTypeInfo::CrossTileIndex::NotRequired,
                                        .tileKind = LayerTypeInfo::TileKind::Geometry};
    return &typeInfo;
}

TunnelLayer::TunnelLayer(const std::string& layerID, const std::string& sourceID)
    : Layer(makeMutable<TunnelLayerImpl>(layerID, sourceID)) {}

TunnelLayer::TunnelLayer(Immutable<TunnelLayerImpl> impl_)
    : Layer(std::move(impl_)) {}

TunnelLayer::~TunnelLayer() {
    weakFactory.invalidateWeakPtrs();
}

const TunnelLayerImpl& TunnelLayer::impl() const {
    return static_cast<const TunnelLayerImpl&>(*baseImpl);
}

const tunnels::TunnelColors& TunnelLayer::getColors() const {
    return impl().colors;
}

void TunnelLayer::setColors(const tunnels::TunnelColors& colors) {
    if (colors.surface == getColors().surface && colors.concrete == getColors().concrete &&
        colors.parapet == getColors().parapet) {
        return;
    }
    auto impl_ = makeMutable<TunnelLayerImpl>(impl());
    impl_->colors = colors;
    baseImpl = std::move(impl_);
    observer->onLayerChanged(*this);
}

std::unique_ptr<Layer> TunnelLayer::cloneRef(const std::string& id) const {
    auto impl_ = makeMutable<TunnelLayerImpl>(impl());
    impl_->id = id;
    return std::make_unique<TunnelLayer>(std::move(impl_));
}

Mutable<Layer::Impl> TunnelLayer::mutableBaseImpl() const {
    return staticMutableCast<Layer::Impl>(makeMutable<TunnelLayerImpl>(impl()));
}

std::optional<conversion::Error> TunnelLayer::setPropertyInternal(const std::string&, const conversion::Convertible&) {
    return conversion::Error{"layer doesn't support this property"};
}

} // namespace style
} // namespace mln
