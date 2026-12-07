#include <mln/style/layers/object_layer.hpp>

#include <mln/style/conversion_impl.hpp>
#include <mln/style/layer_observer.hpp>
#include <mln/style/layers/object_layer_impl.hpp>

namespace mln {
namespace style {

ObjectLayer::ObjectLayer(const std::string& layerID, const std::string& sourceID)
    : Layer(makeMutable<Impl>(layerID, sourceID)) {}

ObjectLayer::ObjectLayer(Immutable<Impl> impl_)
    : Layer(std::move(impl_)) {}

ObjectLayer::~ObjectLayer() {
    weakFactory.invalidateWeakPtrs();
}

const ObjectLayer::Impl& ObjectLayer::impl() const {
    return static_cast<const Impl&>(*baseImpl);
}

Mutable<ObjectLayer::Impl> ObjectLayer::mutableImpl() const {
    return makeMutable<Impl>(impl());
}

Mutable<Layer::Impl> ObjectLayer::mutableBaseImpl() const {
    return staticMutableCast<Layer::Impl>(mutableImpl());
}

std::unique_ptr<Layer> ObjectLayer::cloneRef(const std::string& id_) const {
    auto impl_ = mutableImpl();
    impl_->id = id_;
    return std::make_unique<ObjectLayer>(std::move(impl_));
}

void ObjectLayer::change(const std::function<void(Impl&)>& edit) {
    auto impl_ = mutableImpl();
    edit(*impl_);
    if (*impl_ == impl()) return;
    baseImpl = std::move(impl_);
    observer->onLayerChanged(*this);
}

StyleProperty ObjectLayer::getProperty(const std::string&) const {
    return {};
}

std::optional<conversion::Error> ObjectLayer::setPropertyInternal(const std::string&, const conversion::Convertible&) {
    return conversion::Error{"layer doesn't support this property"};
}

} // namespace style
} // namespace mln
