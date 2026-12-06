#pragma once

#include <mln/style/layer_impl.hpp>
#include <mln/style/layer_properties.hpp>

namespace mln {
namespace style {

/// The `parchment-decks` layer's internals: its source and source-layer (the tile's `bridge_decks` features). It reads
/// each tile's deck pieces whether or not the tile has that source-layer.
class DeckLayerImpl final : public Layer::Impl {
public:
    using Layer::Impl::Impl;

    bool hasLayoutDifference(const Layer::Impl&) const override;
    void stringifyLayout(rapidjson::Writer<rapidjson::StringBuffer>&) const override {}

    DECLARE_LAYER_TYPE_INFO;
};

class DeckLayerProperties final : public LayerProperties {
public:
    explicit DeckLayerProperties(Immutable<DeckLayerImpl> impl)
        : LayerProperties(std::move(impl)) {}

    expression::Dependency getDependencies() const noexcept override { return expression::Dependency::None; }
};

} // namespace style
} // namespace mln
