#pragma once

#include <mln/style/layer.hpp>
#include <mln/style/layer_impl.hpp>
#include <mln/style/layer_properties.hpp>
#include <mln/tunnels/tunnel_build.hpp>

namespace mln {
namespace style {

/// The `parchment-tunnels` layer's internals: its source (Barrelman's tunnel cuts) and the colours the portals are
/// drawn in. Added by `Map::setTunnels`; a style can name it too.
class TunnelLayerImpl final : public Layer::Impl {
public:
    using Layer::Impl::Impl;

    bool hasLayoutDifference(const Layer::Impl&) const override;
    void stringifyLayout(rapidjson::Writer<rapidjson::StringBuffer>&) const override {}

    /// The web's light palette until the map sets one
    tunnels::TunnelColors colors{
        .surface = {0.47, 0.492, 0.53}, .concrete = {0.88, 0.88, 0.9}, .parapet = {0.96, 0.96, 0.97}};

    DECLARE_LAYER_TYPE_INFO;
};

class TunnelLayerProperties final : public LayerProperties {
public:
    explicit TunnelLayerProperties(Immutable<TunnelLayerImpl> impl)
        : LayerProperties(std::move(impl)) {}

    expression::Dependency getDependencies() const noexcept override { return expression::Dependency::None; }
};

/// The tunnel layer as the style holds it: no paint or layout properties, only its colours
class TunnelLayer final : public Layer {
public:
    TunnelLayer(const std::string& layerID, const std::string& sourceID);
    explicit TunnelLayer(Immutable<TunnelLayerImpl>);
    ~TunnelLayer() final;

    const tunnels::TunnelColors& getColors() const;
    void setColors(const tunnels::TunnelColors&);

    StyleProperty getProperty(const std::string&) const final { return {}; }
    std::unique_ptr<Layer> cloneRef(const std::string& id) const final;

protected:
    Mutable<Layer::Impl> mutableBaseImpl() const final;
    std::optional<conversion::Error> setPropertyInternal(const std::string& name,
                                                         const conversion::Convertible& value) final;

private:
    const TunnelLayerImpl& impl() const;
};

} // namespace style
} // namespace mln
