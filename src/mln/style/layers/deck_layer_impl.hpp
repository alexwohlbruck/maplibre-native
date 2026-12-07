#pragma once

#include <mln/style/layer_impl.hpp>
#include <mln/style/layer_properties.hpp>
#include <mln/style/layers/deck_layer.hpp>

namespace mln {
namespace style {

/// The deck layer's internals. Its tiles' deck pieces are read whether or not a tile has its source-layer.
class DeckLayer::Impl final : public Layer::Impl {
public:
    using Layer::Impl::Impl;

    bool hasLayoutDifference(const Layer::Impl&) const override;
    void stringifyLayout(rapidjson::Writer<rapidjson::StringBuffer>&) const override {}

    bool drawn = true;
    float opacity = 1;
    bool hdRoads = true;
    DeckPalette palette = DeckPalette::light();
    Routes routes;
    double travelled = -1;
    std::string labelSourceID;

    DECLARE_LAYER_TYPE_INFO;
};

class DeckLayerProperties final : public LayerProperties {
public:
    explicit DeckLayerProperties(Immutable<DeckLayer::Impl> impl)
        : LayerProperties(std::move(impl)) {
        renderPasses = 1u << 1u; // Translucent pass.
    }

    expression::Dependency getDependencies() const noexcept override { return expression::Dependency::None; }
};

} // namespace style
} // namespace mln
