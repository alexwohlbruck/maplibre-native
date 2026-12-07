#pragma once

#include <mln/objects/models.hpp>
#include <mln/objects/object_specs.hpp>
#include <mln/objects/palette.hpp>
#include <mln/style/layer_impl.hpp>
#include <mln/style/layer_properties.hpp>
#include <mln/style/layers/object_layer.hpp>

#include <map>
#include <memory>
#include <string>

namespace mln {

class ObjectBucket;

namespace objects {
/// The drawn tiles of every object layer's source, which the drawing layer gathers over. Render thread only.
struct ObjectScene {
    std::map<ObjectSource, std::vector<GatherTile>> tiles;
    /// The buckets behind `tiles`, in the same order.
    std::map<ObjectSource, std::vector<std::shared_ptr<const ObjectBucket>>> buckets;
    /// Each source's drawn tiles and their data, as a key that changes with them.
    std::map<ObjectSource, std::string> keys;
};
} // namespace objects

namespace style {

/// The object layer's internals. Only the role lays tiles out; the rest is read while drawing.
class ObjectLayer::Impl final : public Layer::Impl {
public:
    using Layer::Impl::Impl;

    bool hasLayoutDifference(const Layer::Impl&) const override;
    void stringifyLayout(rapidjson::Writer<rapidjson::StringBuffer>&) const override {}

    bool operator==(const Impl& other) const {
        return role == other.role && models == other.models && dark == other.dark && seasons == other.seasons &&
               year == other.year && opacity == other.opacity && reducedMotion == other.reducedMotion &&
               visibility == other.visibility &&
               scene == other.scene && draws == other.draws;
    }

    objects::ObjectSource role = objects::ObjectSource::Detail;
    std::shared_ptr<const objects::ModelLibrary> models;
    bool dark = false;
    bool seasons = false;
    double year = objects::midsummer;
    float opacity = 1;
    bool reducedMotion = false;
    /// Shared by the map's object layers; the one that `draws` gathers every source's tiles from it.
    std::shared_ptr<objects::ObjectScene> scene;
    bool draws = false;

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
