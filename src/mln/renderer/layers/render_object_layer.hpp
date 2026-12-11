#pragma once

#include <mln/map/render_quality.hpp>
#include <mln/objects/births.hpp>
#include <mln/objects/flutter.hpp>
#include <mln/objects/object_specs.hpp>
#include <mln/renderer/render_layer.hpp>
#include <mln/renderer/render_shading.hpp>
#include <mln/shaders/object_layer_ubo.hpp>
#include <mln/style/layers/object_layer_impl.hpp>
#include <mln/util/timer.hpp>

#include <deque>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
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
        /// Hash of the mesh and DEM tiles sampled for this point (0 when uncacheable)
        uint64_t terrainSampleKey = 0;
        /// A plant that grows in: where it stands, and when it was born and started to leave, on the layer's clock
        std::optional<int64_t> key;
        std::optional<double> born, died, missingSince;
    };

    bool hasCasts() const override { return !batches.empty(); }
    void castKey(std::vector<double>&) const override;
    void drawCast(bool sun, RenderOrchestrator&, PaintParameters&, const shading::Mat4& toClip, double least) override;
    void uploadCasts(gfx::UploadPass&) override;
    void drawLights(RenderOrchestrator&, PaintParameters&, const shading::Mat4& toClip) override;
    void receive(gfx::Context&, const RenderShading&) override;

    /// How many objects are drawn, by model.
    std::map<std::string, std::size_t> drawnCounts() const;
    /// How to ask for another frame while plants grow in or leave
    void setInvalidate(std::function<void()> fn) { invalidate = std::move(fn); }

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
    /// Gather every source's placements (again only when `regather`; else the last gather's) and stand each on the
    /// ground.
    /// False when the gather was handed to a worker and nothing was placed yet
    bool place(const TransformState&, const PaintParameters&, bool regather);
    /// The drawn tiles and the view for a gather, with the feature cache for those tiles
    objects::Gather makeGather(const TransformState&);
    /// Run the gather on a worker and place again with what it finds
    void gatherInBackground(objects::Gather);
    /// Stand a placed object on the ground, lawns and decks; false when a deck it must keep clear of is too close
    bool stand(Placed&, const PaintParameters&) const;
    enum class RestandResult { Unchanged, Moved, Rejected };
    /// Stand the objects placed already on new ground in place; Rejected if one would now be left out
    RestandResult restand(const PaintParameters&);
    /// Sort the placed objects into batches around the view and draw them: a model already drawn keeps its
    /// drawables and has its instances written again, unless `rebuild`.
    void arrange(gfx::Context&, const TransformState&, bool rebuild);
    /// Seconds on the layer's own clock, which the shader's growth reads too
    double clock() const;
    /// Give each plant placed for the first time a moment to grow in from, rippling out from the middle of the view
    void birth(const TransformState&);
    /// The plants the last gather had and this one lost, still to be drawn while they linger or shrink away
    void leave(std::vector<Placed>& previous, const std::set<std::size_t>& outOfRange, const objects::View&);

    struct Primitive {
        std::shared_ptr<gfx::VertexVectorBase> vertices;
        std::shared_ptr<gfx::IndexVectorBase> indices;
        std::size_t vertexCount = 0;
        std::size_t indexCount = 0;
    };
    const std::vector<Primitive>& primitivesOf(gfx::Context&, const std::string& model);
    /// One model's drawables, kept from one arrangement to the next while the model stays in view
    struct ModelDraw {
        std::shared_ptr<gfx::VertexVectorBase> instances;
        std::vector<gfx::Drawable*> parts;
        std::vector<bool> partStaticCutout;
        std::vector<bool> partIsCutout;
        std::array<std::vector<gfx::Drawable*>, 2> casts;
        std::string castModel;
        double tallest = 0;
        /// When it left the arrangement; its drawables are kept, switched off
        std::optional<TimePoint> idleSince;
    };
    void buildModel(gfx::Context&,
                    const std::string& model,
                    ModelDraw&,
                    bool ghost,
                    bool batchGrowing,
                    double year,
                    objects::ObjectFlavor flavor,
                    const objects::SeasonRamps&);
    void updatePartShaders(ModelDraw&, bool batchGrowing);
    void buildCasts(gfx::Context&, const std::string& model, bool stretched, ModelDraw&);
    /// Draws the model's batch at its new size, its instances already written.
    void resize(gfx::Context&, const std::string& model, ModelDraw&);

    struct Batch {
        std::string model;
        std::size_t count = 0;
    };

    gfx::ShaderProgramBasePtr shader;
    gfx::ShaderProgramBasePtr opaqueShader;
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
    uint64_t lastCastHash = 0;
    bool anyGrowingCutout = false;
    /// Whether an arrangement has written the casts' instances or added casts since they were last uploaded
    bool castsChanged = true;
    shaders::ObjectPropsUBO props{};
    std::shared_ptr<gfx::Texture2D> ramps;
    const objects::SeasonRamps* uploadedRamps = nullptr;

    std::shared_ptr<const objects::ModelLibrary> library;
    std::map<std::string, std::vector<Primitive>> primitives;

    /// The drawn tiles' buckets, held while they draw.
    std::map<CanonicalTileID, std::shared_ptr<const ObjectBucket>> buckets;
    /// The lowest zoom each drawn tile is read at, which leads the web's tile order.
    std::map<CanonicalTileID, uint8_t> readZoom;
    /// Buckets and gathered placements backing `Placed::placement` pointers without copying each placement.
    std::vector<std::shared_ptr<const ObjectBucket>> placedBuckets;
    std::shared_ptr<const std::vector<objects::Placement>> placedGathered;
    /// What the specs placed at the last gather, kept for placing again when only the ground has changed
    std::shared_ptr<const std::vector<objects::Placement>> gathered;
    std::map<std::string, ModelDraw> modelDraws;
    /// The features read from the drawn tiles, kept until they change
    std::shared_ptr<objects::FeatureCache> featureCache;
    /// What every drawable's look depends on: the theme, the plants' year, see-through or not, the models
    std::string drawnLook;
    /// What the plants still leaving were placed as, which outlive the gather that placed them
    std::deque<objects::Placement> leavingPlacements;
    std::vector<objects::Births> births;
    TimePoint epoch = Clock::now();
    double growingUntil = 0;
    /// The flags' wave: the parts that flutter, with their uniforms at rest, and where the fluttering objects stand
    struct FlutterPart {
        gfx::Drawable* drawable;
        shaders::ObjectDrawableUBO ubo;
    };
    objects::Flutter flutter;
    std::vector<FlutterPart> flutterParts;
    std::vector<LatLng> flutterPlaces;
    float flutterGain = 0;
    std::optional<std::array<double, 5>> lastCamera;
    /// Start, run or stop the flags' wave for this frame.
    void updateFlutter(gfx::Context&, const TransformState&);
    bool continuous = false;
    std::optional<double> leaveCheckAt;
    double scheduledLeaveWake = -1;
    std::optional<util::Timer> leaveTimer;
    void scheduleLeaveWake(double delaySeconds);
    void cancelLeaveWake();
    std::function<void()> invalidate;
    objects::GatherMemory memory;
    /// While the map moves, a gather runs on a worker with the memory and feature cache handed to it, and the objects
    /// keep the last gather's until it answers; a gather asked for meanwhile runs after it
    bool gathering = false;
    bool gatherAgain = false;
    bool gatherDeferred = false;
    double lastGatherStartSec = -1e9;
    double lastCamMoveSec = -1e9;
    double lastMoveLat = std::numeric_limits<double>::quiet_NaN();
    double lastMoveLng = 0;
    double lastMoveZoom = 0;
    double lastMovePitch = 0;
    double lastMoveBearing = 0;
    bool cameraMovingFrame = false;
    /// A background gather has answered and its objects are not placed yet
    bool gatheredUnplaced = false;
    std::shared_ptr<int> alive = std::make_shared<int>(0);
    std::vector<Placed> placed;
    std::string placedKey;
    /// The ground the placed objects stand on: the terrain's height index and exaggeration
    std::string groundKey;
    std::string gatheredKey;
    bool stale = true;

    RenderQuality quality = RenderQuality::High;
    std::array<double, 2> origin{0, 0};
    double arrangedZoom = -1;
    std::vector<Batch> batches;
};

} // namespace mln
