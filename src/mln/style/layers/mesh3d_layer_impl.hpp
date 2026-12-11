#pragma once

#include <mln/style/layer_impl.hpp>
#include <mln/style/layer_properties.hpp>
#include <mln/style/layers/mesh3d_layer.hpp>

namespace mln {
namespace style {

class Mesh3DLayer::Impl final : public Layer::Impl {
public:
    using Layer::Impl::Impl;

    bool hasLayoutDifference(const Layer::Impl&) const override { return false; }
    void stringifyLayout(rapidjson::Writer<rapidjson::StringBuffer>&) const override {}

    DECLARE_LAYER_TYPE_INFO;
};

class Mesh3DLayerProperties final : public LayerProperties {
public:
    explicit Mesh3DLayerProperties(Immutable<Mesh3DLayer::Impl> impl)
        : LayerProperties(std::move(impl)) {
        renderPasses = 1u << 1u; // Translucent pass.
    }

    expression::Dependency getDependencies() const noexcept override { return expression::Dependency::None; }
};

} // namespace style
} // namespace mln
