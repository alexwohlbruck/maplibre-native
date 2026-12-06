#pragma once

#include <mln/renderer/layer_tweaker.hpp>
#include <mln/renderer/tile_fades.hpp>

#include <string>

namespace mln {

/**
    Fill layer specific tweaker
 */
class FillLayerTweaker : public LayerTweaker {
public:
    FillLayerTweaker(std::string id_,
                     Immutable<style::LayerProperties> properties,
                     std::shared_ptr<const TileFades> tileFades_ = nullptr)
        : LayerTweaker(std::move(id_), properties),
          tileFades(std::move(tileFades_)) {}

public:
    ~FillLayerTweaker() override = default;

    void execute(LayerGroupBase&, const PaintParameters&) override;

private:
    std::shared_ptr<const TileFades> tileFades;
    gfx::UniformBufferPtr evaluatedPropsUniformBuffer;

#if MLN_UBO_CONSOLIDATION
    gfx::UniformBufferPtr drawableUniformBuffer;
    gfx::UniformBufferPtr tilePropsUniformBuffer;
#endif
};

} // namespace mln
