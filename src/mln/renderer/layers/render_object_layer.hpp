#pragma once

#include <mln/objects/object_specs.hpp>
#include <mln/renderer/render_layer.hpp>
#include <mln/renderer/render_shading.hpp>
#include <mln/shaders/object_layer_ubo.hpp>
#include <mln/style/layers/object_layer_impl.hpp>

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace mln {

namespace gfx {
class IndexVectorBase;
class VertexVectorBase;
class Texture2D;
} // namespace gfx

class ObjectBucket;

/// 3D objects, one model instanced per object (the web app's `ObjectLayer`). Every drawn tile's bucket holds what it
/// places; the layer stands each on the ground once, then sorts them into a batch per model around the view, a model's
/// cheap far variant past 850 ground pixels of the centre, and draws each batch's parts in one instanced call.
class RenderObjectLayer final : public RenderLayer, public ShadingCaster {
public:
    explicit RenderObjectLayer(Immutable<style::ObjectLayer::Impl>);
    ~RenderObjectLayer() override;

    void update(gfx::ShaderRegistry&,
                gfx::Context&,
                const TransformState&,
                const std::shared_ptr<UpdateParameters>&,
                const PaintParameters&,
                const RenderTree&,
                UniqueChangeRequestVec&) override;

    void layerChanged(const TransitionParameters&,
                      const Immutable<style::Layer::Impl>&,
                      UniqueChangeRequestVec&) override;
    std::size_t removeAllDrawables() override;

    /// One object, stood on the ground: what does not change when the camera moves (the web's `Placed`).
    struct Placed {
        const objects::Placement* placement;
        double x, y, z;
        double perMetre;
        double gx, gy;
        /// Metres it stands over the ground, on a landmark's lawn
        double raised = 0;
    };

    bool hasCasts() const override { return !batches.empty(); }
    void castKey(std::vector<double>&) const override;
    void drawCast(bool sun, RenderOrchestrator&, PaintParameters&, const shading::Mat4& toClip, double least) override;
    void uploadCasts(gfx::UploadPass&) override;
    void drawLights(RenderOrchestrator&, PaintParameters&, const shading::Mat4& toClip) override;
    void receive(gfx::Context&, const RenderShading&) override;

    /// How many objects are drawn, by model.
    std::map<std::string, std::size_t> drawnCounts() const;

private:
    void transition(const TransitionParameters&) override {}
    void evaluate(const PropertyEvaluationParameters&) override;
    bool hasTransition() const override { return false; }
    bool hasCrossfade() const override { return false; }
    bool is3D() const override { return true; }

    const style::ObjectLayer::Impl& impl() const;

    /// Publish this layer's drawn tiles to the scene the drawing layer gathers over.
    void publish();
    /// What the gather reads of the view.
    objects::View viewOf(const TransformState&) const;
    /// Gather every source's placements and stand each on the ground.
    void place(const TransformState&, const PaintParameters&);
    /// Sort the placed objects into batches around the view and build their drawables.
    void arrange(gfx::Context&, const TransformState&);

    struct Primitive {
        std::shared_ptr<gfx::VertexVectorBase> vertices;
        std::shared_ptr<gfx::IndexVectorBase> indices;
        std::size_t vertexCount = 0;
        std::size_t indexCount = 0;
    };
    const std::vector<Primitive>& primitivesOf(gfx::Context&, const std::string& model);
    void buildCasts(gfx::Context&,
                    const std::string& model,
                    bool stretched,
                    double tallest,
                    const std::shared_ptr<gfx::VertexVectorBase>& instances);

    struct Batch {
        std::string model;
        std::size_t count = 0;
    };

    gfx::ShaderProgramBasePtr shader;
    gfx::ShaderProgramBasePtr castShader;
    gfx::ShaderProgramBasePtr poolShader;
    /// The pool each lamp throws, drawn into the shading's lamplight; the glow round each lamp's head
    std::shared_ptr<LayerGroupBase> lightsGroup;
    gfx::Drawable* pools = nullptr;
    gfx::Drawable* glows = nullptr;
    std::array<float, 2> billboard{0, 0};
    /// Into the sun's map, and from overhead into the occlusion; each drawable with its batch's tallest object
    std::array<std::shared_ptr<LayerGroupBase>, 2> castGroups;
    std::array<std::vector<std::pair<gfx::Drawable*, double>>, 2> castHeights;
    uint64_t castVersion = 0;
    shaders::ObjectPropsUBO props{};
    std::shared_ptr<gfx::Texture2D> ramps;
    const objects::SeasonRamps* uploadedRamps = nullptr;

    std::shared_ptr<const objects::ModelLibrary> library;
    std::map<std::string, std::vector<Primitive>> primitives;

    /// The drawn tiles' buckets, held while they draw.
    std::map<CanonicalTileID, std::shared_ptr<const ObjectBucket>> buckets;
    /// The lowest zoom each drawn tile is read at, which leads the web's tile order.
    std::map<CanonicalTileID, uint8_t> readZoom;
    std::vector<objects::Placement> placements;
    objects::GatherMemory memory;
    std::vector<Placed> placed;
    std::string placedKey;
    bool stale = true;

    std::array<double, 2> origin{0, 0};
    double arrangedZoom = -1;
    std::vector<Batch> batches;
};

} // namespace mln
