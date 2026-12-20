#pragma once

#include <mln/layout/pattern_layout.hpp>
#include <mln/renderer/paint_property_binder.hpp>
#include <mln/renderer/render_layer.hpp>
#include <mln/renderer/tile_fades.hpp>
#include <mln/shaders/uniforms.hpp>
#include <mln/style/image_impl.hpp>
#include <mln/style/layers/line_layer_impl.hpp>
#include <mln/style/layers/line_layer_properties.hpp>

#include <memory>

namespace mln {

namespace gfx {
class ShaderGroup;
class UniformBuffer;
using ShaderGroupPtr = std::shared_ptr<ShaderGroup>;
using UniformBufferPtr = std::shared_ptr<UniformBuffer>;
} // namespace gfx

class LineBucket;
class LineLayerTweaker;
using LineBinders = PaintPropertyBinders<style::LinePaintProperties::DataDrivenProperties>;
using LineLayerTweakerPtr = std::shared_ptr<LineLayerTweaker>;

class RenderLineLayer final : public RenderLayer {
public:
    explicit RenderLineLayer(Immutable<style::LineLayer::Impl>);
    ~RenderLineLayer() override;

    /// Generate any changes needed by the layer
    void update(gfx::ShaderRegistry &,
                gfx::Context &,
                const TransformState &,
                const std::shared_ptr<UpdateParameters> &,
                const PaintParameters &,
                const RenderTree &,
                UniqueChangeRequestVec &) override;

private:
    void transition(const TransitionParameters &) override;
    void evaluate(const PropertyEvaluationParameters &) override;
    bool hasTransition() const override;
    bool hasCrossfade() const override;
    bool isFadingTiles() const override { return tileFades->isFading(); }
    void prepare(const LayerPrepareParameters &) override;

    bool queryIntersectsFeature(const GeometryCoordinates &,
                                const GeometryTileFeature &,
                                float,
                                const TransformState &,
                                float,
                                const TileProjector &,
                                const FeatureState &) const override;

    void captureRenderedFeatures(const LineBucket &,
                                 const RenderTile &,
                                 const LineBinders &,
                                 const style::LinePaintProperties::PossiblyEvaluated &,
                                 const TransformState &,
                                 const TransformParameters &);

    // Paint properties
    style::LinePaintProperties::Unevaluated unevaluated;

    std::shared_ptr<TileFades> tileFades = std::make_shared<TileFades>();

    /// Which program and binder layout this layer's drawables need under its current paint.
    std::size_t drawableStructure() const;
    float getLineWidth(const GeometryTileFeature &, float, const FeatureState &) const;
    void updateColorRamp();

    std::shared_ptr<PremultipliedImage> colorRamp;
    // The global-state snapshot used to generate the cached color ramp and detect when it needs to be rebuilt.
    std::shared_ptr<const GlobalStateMap> colorRampGlobalState;
    gfx::Texture2DPtr colorRampTexture2D;

    gfx::ShaderGroupPtr lineShaderGroup;
    gfx::ShaderGroupPtr lineGradientShaderGroup;
    gfx::ShaderGroupPtr lineSDFShaderGroup;
    gfx::ShaderGroupPtr lineGradientSDFShaderGroup;
    gfx::ShaderGroupPtr linePatternShaderGroup;

    /// How the drawables are built: flat (draped, or terrain off), split into an underground and an overground pass,
    /// or whole and untested (`line-depth-occlusion-factor: 0`)
    enum class ElevationMode : uint8_t {
        Flat,
        Split,
        Unoccluded
    };
    ElevationMode elevationMode = ElevationMode::Flat;
    /// Whether a drawable per tile draws the parts 3D features hide (`line-occlusion-opacity`)
    bool drawsOccluded = false;
};

} // namespace mln
