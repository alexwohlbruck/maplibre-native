#include <mln/style/layers/mesh3d_layer.hpp>

#include <mln/style/conversion_impl.hpp>
#include <mln/style/layers/mesh3d_layer_impl.hpp>

namespace mln {
namespace style {

Mesh3DLayer::Mesh3DLayer(const std::string& layerID, const std::string& sourceID)
    : Layer(makeMutable<Impl>(layerID, sourceID)) {}

Mesh3DLayer::Mesh3DLayer(Immutable<Impl> impl_)
    : Layer(std::move(impl_)) {}

Mesh3DLayer::~Mesh3DLayer() {
    weakFactory.invalidateWeakPtrs();
}

const Mesh3DLayer::Impl& Mesh3DLayer::impl() const {
    return static_cast<const Impl&>(*baseImpl);
}

Mutable<Mesh3DLayer::Impl> Mesh3DLayer::mutableImpl() const {
    return makeMutable<Impl>(impl());
}

Mutable<Layer::Impl> Mesh3DLayer::mutableBaseImpl() const {
    return staticMutableCast<Layer::Impl>(mutableImpl());
}

std::unique_ptr<Layer> Mesh3DLayer::cloneRef(const std::string& id_) const {
    auto impl_ = mutableImpl();
    impl_->id = id_;
    return std::make_unique<Mesh3DLayer>(std::move(impl_));
}

StyleProperty Mesh3DLayer::getProperty(const std::string&) const {
    return {};
}

std::optional<conversion::Error> Mesh3DLayer::setPropertyInternal(const std::string&, const conversion::Convertible&) {
    return conversion::Error{"layer doesn't support this property"};
}

} // namespace style
} // namespace mln
