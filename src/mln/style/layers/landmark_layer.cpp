#include <mln/style/layers/landmark_layer.hpp>

#include <mln/style/conversion_impl.hpp>
#include <mln/style/layer_observer.hpp>
#include <mln/style/layers/landmark_layer_impl.hpp>

namespace mln {
namespace style {

LandmarkLayer::LandmarkLayer(const std::string& layerID, const std::string& sourceID)
    : Layer(makeMutable<Impl>(layerID, sourceID)) {}

LandmarkLayer::LandmarkLayer(Immutable<Impl> impl_)
    : Layer(std::move(impl_)) {}

LandmarkLayer::~LandmarkLayer() {
    weakFactory.invalidateWeakPtrs();
}

const LandmarkLayer::Impl& LandmarkLayer::impl() const {
    return static_cast<const Impl&>(*baseImpl);
}

Mutable<LandmarkLayer::Impl> LandmarkLayer::mutableImpl() const {
    return makeMutable<Impl>(impl());
}

Mutable<Layer::Impl> LandmarkLayer::mutableBaseImpl() const {
    return staticMutableCast<Layer::Impl>(mutableImpl());
}

std::unique_ptr<Layer> LandmarkLayer::cloneRef(const std::string& id_) const {
    auto impl_ = mutableImpl();
    impl_->id = id_;
    return std::make_unique<LandmarkLayer>(std::move(impl_));
}

void LandmarkLayer::change(const std::function<void(Impl&)>& edit) {
    auto impl_ = mutableImpl();
    edit(*impl_);
    if (*impl_ == impl()) return;
    baseImpl = std::move(impl_);
    observer->onLayerChanged(*this);
}

StyleProperty LandmarkLayer::getProperty(const std::string&) const {
    return {};
}

std::optional<conversion::Error> LandmarkLayer::setPropertyInternal(const std::string&, const conversion::Convertible&) {
    return conversion::Error{"layer doesn't support this property"};
}

} // namespace style
} // namespace mln
