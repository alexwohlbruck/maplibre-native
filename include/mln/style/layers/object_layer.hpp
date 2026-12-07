#pragma once

#include <mln/style/layer.hpp>

namespace mln {
namespace style {

/// The `parchment-objects` layer: 3D models instanced over a vector source's features (the web app's `ObjectLayer`).
/// Which object specs it runs follows its source's role; `Map::setObjects` adds one for each source that carries
/// objects and removes them again.
class ObjectLayer final : public Layer {
public:
    ObjectLayer(const std::string& layerID, const std::string& sourceID);
    ~ObjectLayer() override;

    StyleProperty getProperty(const std::string&) const final;

    class Impl;
    const Impl& impl() const;
    Mutable<Impl> mutableImpl() const;
    explicit ObjectLayer(Immutable<Impl>);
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
