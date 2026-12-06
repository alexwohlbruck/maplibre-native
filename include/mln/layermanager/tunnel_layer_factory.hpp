#pragma once

#include <mln/layermanager/layer_factory.hpp>

namespace mln {

/// The `parchment-tunnels` layer: tunnel portals cut into the terrain, from Barrelman's `tunnel_cuts` tiles. Core
/// only; `Map::setTunnels` adds it.
class TunnelLayerFactory : public LayerFactory {
protected:
    const style::LayerTypeInfo* getTypeInfo() const noexcept final;
    std::unique_ptr<style::Layer> createLayer(const std::string& id,
                                              const style::conversion::Convertible& value) noexcept final;
    std::unique_ptr<RenderLayer> createRenderLayer(Immutable<style::Layer::Impl>) noexcept final;
};

} // namespace mln
