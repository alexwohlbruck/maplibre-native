#pragma once

#include <mln/renderer/render_layer.hpp>
#include <mln/renderer/buckets/fill_extrusion_bucket.hpp>
#include <mln/style/layers/fill_extrusion_layer_impl.hpp>
#include <mln/style/layers/fill_extrusion_layer_properties.hpp>
#include <mln/shading/sun_light.hpp>

#include <array>
#include <functional>
#include <map>

namespace mln {

class RenderOrchestrator;
class RenderTerrain;

class RenderFillExtrusionLayer final : public RenderLayer {
public:
    explicit RenderFillExtrusionLayer(Immutable<style::FillExtrusionLayer::Impl>);
    ~RenderFillExtrusionLayer() override;

    /// Whether the layer casts and is shaded (`fill-extrusion-cast-shadows`) and draws at all
    bool castsShadows() const;

    /// The shading's maps the layer's tiles are drawn into: depth from the sun, footprints from overhead, and what lit
    /// buildings spill from overhead
    enum class CastPass : uint8_t {
        Sun,
        Occlusion,
        Lit
    };
    using TileMatrix = std::function<shading::Mat4(const OverscaledTileID&)>;

    /// Whether the layer has tiles to cast
    bool hasCasts() const;
    /// Appends what the shading's maps read of the layer's tiles, to tell whether they have changed
    void castKey(std::vector<double>& key, double zoom, const PaintParameters&) const;
    /// Draws the layer's tiles into a shading map, in the render pass open, `tileMatrix` placing each tile
    void drawCast(CastPass,
                  RenderOrchestrator&,
                  PaintParameters&,
                  const TileMatrix& tileMatrix,
                  const gfx::UniformBufferPtr& shading);
    void uploadCasts(gfx::UploadPass&);

    /// Reads the ground each tile's buildings stand on off the terrain as drawn this frame, once the terrain has been
    /// updated. Returns true if any tile was deferred while moving and needs another frame.
    bool updateGround(const RenderTerrain&, bool cameraMoving = false);

    std::size_t removeAllDrawables() override;
    void markLayerRenderable(bool willRender, UniqueChangeRequestVec& changes) override;

private:
    void transition(const TransitionParameters &) override;
    void evaluate(const PropertyEvaluationParameters &) override;
    bool hasTransition() const override;
    bool hasCrossfade() const override;
    bool is3D() const override;

    /// Generate any changes needed by the layer
    void update(gfx::ShaderRegistry &,
                gfx::Context &,
                const TransformState &,
                const std::shared_ptr<UpdateParameters> &,
                const PaintParameters &,
                const RenderTree &,
                UniqueChangeRequestVec &) override;

    bool queryIntersectsFeature(const GeometryCoordinates &,
                                const GeometryTileFeature &,
                                float,
                                const TransformState &,
                                float,
                                const TileProjector &,
                                const FeatureState &) const override;

    void captureRenderedFeatures(const FillExtrusionBucket &,
                                 const RenderTile &,
                                 const FillExtrusionBinders &,
                                 const style::FillExtrusionPaintProperties::PossiblyEvaluated &,
                                 const TransformState &,
                                 const TransformParameters &);

    void updateCasts(gfx::ShaderRegistry&, gfx::Context&, const std::shared_ptr<UpdateParameters>&);
    void clearCasts();

    // Paint properties
    style::FillExtrusionPaintProperties::Unevaluated unevaluated;

    // The shading's cast drawables, in plain groups the orchestrator does not draw, and the bucket each tile's were
    // built from
    std::array<LayerGroupBasePtr, 3> castGroups;
    std::map<OverscaledTileID, util::SimpleIdentity> castBuckets;
    std::deque<OverscaledTileID> castRetainedOrder;
    unordered_set<OverscaledTileID> castRetainedSet;
    gfx::ShaderGroupPtr castShaderGroup;
#if MLN_USE_FILL_EXTRUSION_INSTANCING
    gfx::ShaderGroupPtr castInstancedShaderGroup;
#endif

    /// Whether the drawables bind the ground buffer: built while terrain is on
    bool grounded = false;
    bool lastOpaque = false;

    gfx::ShaderGroupPtr fillExtrusionGroup;
    gfx::ShaderGroupPtr fillExtrusionPatternGroup;

#if MLN_USE_FILL_EXTRUSION_INSTANCING
    gfx::ShaderGroupPtr fillExtrusionInstancedGroup;
    gfx::ShaderGroupPtr fillExtrusionPatternInstancedGroup;

    using FillExtrusionVertexVector = gfx::VertexVector<FillExtrusionStaticVertex>;
    using TriangleIndexVector = gfx::IndexVector<gfx::Triangles>;

    std::shared_ptr<FillExtrusionVertexVector> staticDataVertices;
    std::shared_ptr<TriangleIndexVector> staticDataIndices;
#endif
};

} // namespace mln
