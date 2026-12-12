#pragma once

#include <mln/gfx/drawable.hpp>
#include <mln/gfx/uniform_buffer.hpp>
#include <mln/renderer/layer_tweaker.hpp>
#include <mln/tunnels/mesh.hpp>

#include <array>
#include <string>

namespace mln {

/// Projects the tunnel meshes, built about an origin in mercator units, lights them with the style's light and shades
/// them with the sun's shadow map
class TunnelLayerTweaker : public LayerTweaker {
public:
    TunnelLayerTweaker(std::string id_, Immutable<style::LayerProperties> properties)
        : LayerTweaker(std::move(id_), std::move(properties)) {}

    ~TunnelLayerTweaker() override = default;

    void execute(LayerGroupBase&, const PaintParameters&) override;

    void setOrigin(const tunnels::Point& origin_) { origin = origin_; }

    /// The shading for this frame: its uniforms, the sun's map, and from mercator units about the origin into the
    /// sun's clip space (identity without the map)
    void setShading(gfx::UniformBufferPtr uniforms, gfx::Texture2DPtr sunMap, const std::array<float, 16>& sunLight_) {
        shadingUBO = std::move(uniforms);
        sunTexture = std::move(sunMap);
        sunLight = sunLight_;
    }

private:
    tunnels::Point origin{0, 0};
    gfx::UniformBufferPtr shadingUBO;
    gfx::Texture2DPtr sunTexture;
    std::array<float, 16> sunLight{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};

} // namespace mln
