#pragma once

#include <mln/style/layer.hpp>

namespace mln {
namespace style {

/// The `parchment-landmarks` layer: hand-made 3D landmarks placed from a vector source (the web app's
/// `LandmarkLayer`), each standing in for the buildings it replaces. `Map::setLandmarks` adds one on the placements and
/// one on each building source the style draws, which it reads for the buildings a model covers.
class LandmarkLayer final : public Layer {
public:
    LandmarkLayer(const std::string& layerID, const std::string& sourceID);
    ~LandmarkLayer() override;

    StyleProperty getProperty(const std::string&) const final;

    class Impl;
    const Impl& impl() const;
    Mutable<Impl> mutableImpl() const;
    explicit LandmarkLayer(Immutable<Impl>);
    std::unique_ptr<Layer> cloneRef(const std::string& id) const final;
    /// Edits the internals, laying tiles out again only when the role changes
    void change(const std::function<void(Impl&)>&);

protected:
    std::optional<conversion::Error> setPropertyInternal(const std::string& name,
                                                         const conversion::Convertible& value) final;
    Mutable<Layer::Impl> mutableBaseImpl() const final;
};

} // namespace style
} // namespace mln
