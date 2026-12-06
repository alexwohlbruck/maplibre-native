#pragma once

#include <mln/renderer/layer_tweaker.hpp>
#include <mln/tunnels/mesh.hpp>

#include <string>

namespace mln {

/// Projects the tunnel meshes, built about an origin in mercator units, and lights them with the style's light
class TunnelLayerTweaker : public LayerTweaker {
public:
    TunnelLayerTweaker(std::string id_, Immutable<style::LayerProperties> properties)
        : LayerTweaker(std::move(id_), std::move(properties)) {}

    ~TunnelLayerTweaker() override = default;

    void execute(LayerGroupBase&, const PaintParameters&) override;

    void setOrigin(const tunnels::Point& origin_) { origin = origin_; }

private:
    tunnels::Point origin{0, 0};
};

} // namespace mln
