#pragma once

#include <mln/map/landmarks.hpp>
#include <mln/style/layer_impl.hpp>
#include <mln/style/layer_properties.hpp>
#include <mln/style/layers/landmark_layer.hpp>
#include <mln/tile/tile_id.hpp>

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace mln {

class GeometryTileData;

namespace landmarks {

/// A building source and source-layer.
using SourceLayer = std::pair<std::string, std::string>;

/// The drawn tiles of each building source, published by their landmark layers for the drawing one. Render thread only.
struct LandmarkScene {
    struct Tile {
        CanonicalTileID id;
        std::shared_ptr<const GeometryTileData> data;
    };
    std::map<SourceLayer, std::vector<Tile>> buildings;
    /// Each building source's drawn tiles, as a key that changes with them.
    std::map<SourceLayer, std::string> keys;
};

enum class LandmarkRole : uint8_t { Placements, Buildings };

} // namespace landmarks

namespace style {

/// The landmark layer's internals. Only the role lays tiles out; the rest is read while drawing.
class LandmarkLayer::Impl final : public Layer::Impl {
public:
    using Layer::Impl::Impl;

    bool hasLayoutDifference(const Layer::Impl&) const override;
    void stringifyLayout(rapidjson::Writer<rapidjson::StringBuffer>&) const override {}

    bool operator==(const Impl& other) const {
        return role == other.role && options == other.options && scene == other.scene &&
               replaceable == other.replaceable && buildings == other.buildings && visibility == other.visibility;
    }

    landmarks::LandmarkRole role = landmarks::LandmarkRole::Placements;
    std::shared_ptr<const LandmarkOptions> options;
    std::shared_ptr<landmarks::LandmarkScene> scene;
    /// Every source and source-layer the style draws buildings and coaster tracks from, which a replaced feature is
    /// marked in (the web's `REPLACEABLE_SOURCE_LAYERS` as the style uses them).
    std::vector<landmarks::SourceLayer> replaceable;
    /// The building sources searched for buildings lying under a model (the web's `buildingSources`).
    std::vector<landmarks::SourceLayer> buildings;

    DECLARE_LAYER_TYPE_INFO;
};

class LandmarkLayerProperties final : public LayerProperties {
public:
    explicit LandmarkLayerProperties(Immutable<LandmarkLayer::Impl> impl)
        : LayerProperties(std::move(impl)) {
        renderPasses = 1u << 1u; // Translucent pass.
    }

    expression::Dependency getDependencies() const noexcept override { return expression::Dependency::None; }
};

} // namespace style
} // namespace mln
