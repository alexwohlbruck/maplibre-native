#include <mln/style/layers/deck_layer.hpp>

#include <mln/style/conversion_impl.hpp>
#include <mln/style/layer_observer.hpp>
#include <mln/style/layers/deck_layer_impl.hpp>

namespace mln {
namespace style {

DeckLayer::DeckLayer(const std::string& layerID, const std::string& sourceID)
    : Layer(makeMutable<Impl>(layerID, sourceID)) {}

DeckLayer::DeckLayer(Immutable<Impl> impl_)
    : Layer(std::move(impl_)) {}

DeckLayer::~DeckLayer() {
    weakFactory.invalidateWeakPtrs();
}

const DeckLayer::Impl& DeckLayer::impl() const {
    return static_cast<const Impl&>(*baseImpl);
}

Mutable<DeckLayer::Impl> DeckLayer::mutableImpl() const {
    return makeMutable<Impl>(impl());
}

Mutable<Layer::Impl> DeckLayer::mutableBaseImpl() const {
    return staticMutableCast<Layer::Impl>(mutableImpl());
}

std::unique_ptr<Layer> DeckLayer::cloneRef(const std::string& id_) const {
    auto impl_ = mutableImpl();
    impl_->id = id_;
    return std::make_unique<DeckLayer>(std::move(impl_));
}

void DeckLayer::change(const std::function<void(Impl&)>& edit) {
    auto impl_ = mutableImpl();
    edit(*impl_);
    baseImpl = std::move(impl_);
    observer->onLayerChanged(*this);
}

bool DeckLayer::isDrawn() const {
    return impl().drawn;
}

void DeckLayer::setDrawn(bool drawn) {
    if (drawn != isDrawn()) change([&](Impl& i) { i.drawn = drawn; });
}

float DeckLayer::getOpacity() const {
    return impl().opacity;
}

void DeckLayer::setOpacity(float opacity) {
    if (opacity != getOpacity()) change([&](Impl& i) { i.opacity = opacity; });
}

bool DeckLayer::getHDRoads() const {
    return impl().hdRoads;
}

void DeckLayer::setHDRoads(bool hdRoads) {
    if (hdRoads != getHDRoads()) change([&](Impl& i) { i.hdRoads = hdRoads; });
}

const DeckPalette& DeckLayer::getPalette() const {
    return impl().palette;
}

void DeckLayer::setPalette(const DeckPalette& palette) {
    if (!(palette == getPalette())) change([&](Impl& i) { i.palette = palette; });
}

const DeckLayer::Routes& DeckLayer::getRoutes() const {
    return impl().routes;
}

void DeckLayer::setRoutes(Routes routes) {
    const auto& now = getRoutes();
    if (routes == now || (routes && now && *routes == *now)) return;
    change([&](Impl& i) { i.routes = std::move(routes); });
}

const std::string& DeckLayer::getLabelSourceID() const {
    return impl().labelSourceID;
}

void DeckLayer::setLabelSourceID(const std::string& id) {
    if (id != getLabelSourceID()) change([&](Impl& i) { i.labelSourceID = id; });
}

double DeckLayer::getTravelled() const {
    return impl().travelled;
}

void DeckLayer::setTravelled(double travelled) {
    if (travelled != getTravelled()) change([&](Impl& i) { i.travelled = travelled; });
}

StyleProperty DeckLayer::getProperty(const std::string&) const {
    return {};
}

std::optional<conversion::Error> DeckLayer::setPropertyInternal(const std::string&, const conversion::Convertible&) {
    return conversion::Error{"layer doesn't support this property"};
}

} // namespace style
} // namespace mln
