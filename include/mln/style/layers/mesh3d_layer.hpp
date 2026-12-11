#pragma once

#include <mln/style/layer.hpp>

namespace mln {
namespace style {

/// A `mesh-3d` layer: draws the textured meshes of a `3d-tiles` source, chosen by screen-space error from the map's
/// camera, at its place in the style. It has no paint or layout properties.
class Mesh3DLayer final : public Layer {
public:
    Mesh3DLayer(const std::string& layerID, const std::string& sourceID);
    ~Mesh3DLayer() override;

    StyleProperty getProperty(const std::string&) const final;

    class Impl;
    const Impl& impl() const;
    Mutable<Impl> mutableImpl() const;
    explicit Mesh3DLayer(Immutable<Impl>);
    std::unique_ptr<Layer> cloneRef(const std::string& id) const final;

protected:
    std::optional<conversion::Error> setPropertyInternal(const std::string& name,
                                                         const conversion::Convertible& value) final;
    Mutable<Layer::Impl> mutableBaseImpl() const final;
};

} // namespace style
} // namespace mln
