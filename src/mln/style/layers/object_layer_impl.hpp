#pragma once

#include <mln/objects/models.hpp>
#include <mln/objects/object_specs.hpp>
#include <mln/objects/palette.hpp>
#include <mln/style/layer_impl.hpp>
#include <mln/style/layer_properties.hpp>
#include <mln/style/layers/object_layer.hpp>

#include <memory>

namespace mln {
namespace style {

/// The object layer's internals. Only the role lays tiles out; the rest is read while drawing.
class ObjectLayer::Impl final : public Layer::Impl {
public:
    using Layer::Impl::Impl;

    bool hasLayoutDifference(const Layer::Impl&) const override;
    void stringifyLayout(rapidjson::Writer<rapidjson::StringBuffer>&) const override {}

    bool operator==(const Impl& other) const {
        return role == other.role && models == other.models && dark == other.dark && seasons == other.seasons &&
               year == other.year && opacity == other.opacity && visibility == other.visibility;
    }

    objects::ObjectSource role = objects::ObjectSource::Detail;
    std::shared_ptr<const objects::ModelLibrary> models;
    bool dark = false;
    bool seasons = false;
    double year = objects::midsummer;
    float opacity = 1;

    DECLARE_LAYER_TYPE_INFO;
};

class ObjectLayerProperties final : public LayerProperties {
public:
    explicit ObjectLayerProperties(Immutable<ObjectLayer::Impl> impl)
        : LayerProperties(std::move(impl)) {
        renderPasses = 1u << 1u; // Translucent pass.
    }

    expression::Dependency getDependencies() const noexcept override { return expression::Dependency::None; }
};

} // namespace style
} // namespace mln
