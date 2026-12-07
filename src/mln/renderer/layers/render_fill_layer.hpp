#pragma once

#include <mln/layout/pattern_layout.hpp>
#include <mln/renderer/buckets/fill_bucket.hpp>
#include <mln/renderer/render_layer.hpp>
#include <mln/renderer/tile_fades.hpp>
#include <mln/gfx/shader_group.hpp>
#include <mln/style/layers/fill_layer_impl.hpp>
#include <mln/style/layers/fill_layer_properties.hpp>

#include <memory>

namespace mln {

class FillLayerTweaker;
using FillLayerTweakerPtr = std::shared_ptr<FillLayerTweaker>;

class RenderFillLayer final : public RenderLayer {
public:
    enum class FillVariant : uint8_t {
        Fill,
        FillPattern,
        FillOutline,
        FillOutlinePattern,
        FillOutlineTriangulated,
        Undefined = 255
    };

public:
    explicit RenderFillLayer(Immutable<style::FillLayer::Impl>);
    ~RenderFillLayer() override;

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

    void captureRenderedFeatures(const FillBucket &,
                                 const RenderTile &,
                                 const FillBinders &,
                                 const style::FillPaintProperties::PossiblyEvaluated &,
                                 const TransformState &,
                                 const TransformParameters &);

    // Paint properties
    style::FillPaintProperties::Unevaluated unevaluated;

    std::shared_ptr<TileFades> tileFades = std::make_shared<TileFades>();

    gfx::ShaderGroupPtr fillShaderGroup;
    gfx::ShaderGroupPtr outlineShaderGroup;
    gfx::ShaderGroupPtr patternShaderGroup;
    gfx::ShaderGroupPtr outlinePatternShaderGroup;

#if MLN_TRIANGULATE_FILL_OUTLINES
    gfx::ShaderGroupPtr outlineTriangulatedShaderGroup;
#endif // MLN_TRIANGULATE_FILL_OUTLINES
};

} // namespace mln
