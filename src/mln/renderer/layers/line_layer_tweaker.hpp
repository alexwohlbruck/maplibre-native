#pragma once

#include <mln/renderer/layer_tweaker.hpp>
#include <mln/renderer/tile_fades.hpp>
#include <mln/style/layers/line_layer_properties.hpp>

#include <mln/shaders/line_layer_ubo.hpp>

#include <memory>
#include <optional>
#include <string>

namespace mln {

namespace gfx {
class Drawable;
class UniformBuffer;
class Texture2D;
using UniformBufferPtr = std::shared_ptr<UniformBuffer>;
} // namespace gfx

/**
    Line layer specific tweaker
 */
class LineLayerTweaker : public LayerTweaker {
public:
    enum class LineType {
        Simple,
        Gradient,
        Pattern,
        SDF,
        GradientSDF
    };

    LineLayerTweaker(std::string id_,
                     Immutable<style::LayerProperties> properties,
                     std::shared_ptr<const TileFades> tileFades_ = nullptr)
        : LayerTweaker(std::move(id_), properties),
          tileFades(std::move(tileFades_)) {}

    ~LineLayerTweaker() override = default;

    /// The program and binder layout its drawables were built for (`RenderLineLayer::drawableStructure`); a tweaker made
    /// for a paint change that keeps it takes over the drawables instead of rebuilding them.
    std::size_t structure = 0;

    void execute(LayerGroupBase&, const PaintParameters&) override;

#if MLN_RENDER_BACKEND_METAL
    using LinePaintProperties = style::LinePaintProperties;
    using Unevaluated = LinePaintProperties::Unevaluated;
    void updateGPUExpressions(const Unevaluated&, TimePoint now);

    template <typename T>
    static constexpr std::size_t propertyIndex() {
        return LinePaintProperties::Tuple<LinePaintProperties::PropertyTypes>::getIndex<T>();
    }
#endif // MLN_RENDER_BACKEND_METAL

private:
    template <typename Property>
    auto evaluate(const PaintParameters& parameters) const;

    std::shared_ptr<const TileFades> tileFades;

    /// Bound in place of a DEM to a line drawn in 3D with terrain off, which samples none
    std::shared_ptr<gfx::Texture2D> flatDEM;

    /// The terrain an elevated line's drawable samples, bound to it, and its pass; zero for a line on the ground
    shaders::LineElevationUBO elevation(gfx::Drawable&,
                                        const UnwrappedTileID&,
                                        std::optional<shaders::LineElevationPass>,
                                        const PaintParameters&);

#if MLN_RENDER_BACKEND_METAL
    template <typename Result>
    std::optional<Result> gpuEvaluate(const LinePaintProperties::PossiblyEvaluated&,
                                      const PaintParameters&,
                                      const std::size_t index) const;
#endif // MLN_RENDER_BACKEND_METAL

protected:
    gfx::UniformBufferPtr evaluatedPropsUniformBuffer;

#if MLN_UBO_CONSOLIDATION
    gfx::UniformBufferPtr drawableUniformBuffer;
    gfx::UniformBufferPtr tilePropsUniformBuffer;
#endif

#if MLN_RENDER_BACKEND_METAL
    gfx::UniformBufferPtr expressionUniformBuffer;
    Unevaluated::GPUExpressions gpuExpressions;
    bool gpuExpressionsUpdated = true;
#endif // MLN_RENDER_BACKEND_METAL

#if MLN_RENDER_BACKEND_METAL || MLN_RENDER_BACKEND_WEBGPU
    shaders::LineExpressionMask expressionMask = shaders::LineExpressionMask::None;
#endif
};

} // namespace mln
