#pragma once

#include <mln/landmarks/landmarks.hpp>
#include <mln/map/render_quality.hpp>
#include <mln/renderer/render_layer.hpp>
#include <mln/renderer/render_shading.hpp>
#include <mln/shaders/landmark_layer_ubo.hpp>
#include <mln/shaders/shading_ubo.hpp>
#include <mln/style/layers/landmark_layer_impl.hpp>
#include <mln/terrain/ground_fill.hpp>
#include <mln/util/chrono.hpp>
#include <mln/util/containers.hpp>
#include <mln/util/feature.hpp>

#include <functional>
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

class AsyncRequest;
class LandmarkBucket;
class Tileset;

namespace terrain {
class GroundSampler;
class TerrainCarver;
} // namespace terrain

/// 3D landmarks drawn in place of the buildings they replace (the web app's `LandmarkLayer`). The layer on the
/// placements gathers what its tiles hold, fetches each model through the FileSource, stands it on the ground whole,
/// and draws it a batch at a time with its own materials; the layers on the building sources publish their tiles for
/// it to find the buildings a model covers. What it replaces it hands to the orchestrator as feature states.
class RenderLandmarkLayer final : public RenderLayer, public ShadingCaster {
public:
    explicit RenderLandmarkLayer(Immutable<style::LandmarkLayer::Impl>);
    ~RenderLandmarkLayer() override;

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
    void layerRemoved(UniqueChangeRequestVec&) override;
    std::size_t removeAllDrawables() override;

    /// A feature state to set (`replaced`: true) or remove, in one source-layer.
    struct StateChange {
        std::string source;
        std::string sourceLayer;
        std::string featureID;
        bool replaced;
    };
    /// What changed in the buildings replaced since the last call
    std::vector<StateChange> takeStateChanges();
    /// Every building the layer still replaces given back, after the changes not yet taken: for a layer going away
    std::vector<StateChange> releaseStates();
    /// Nothing is loading and every change has been handed over; `updated`, asked after the layers update, also waits
    /// on the ground fills, which only an update can make
    bool isLoaded(bool updated = false) const;
    /// How to ask for another frame when a model arrives between frames
    void setInvalidate(std::function<void()> fn) { invalidate = std::move(fn); }
    /// Whether this is the layer that draws (the others only read building tiles)
    bool draws() const;

    /// The credits of the models drawn, as their licences ask.
    const std::vector<std::string>& getCredits() const { return credits; }
    /// What is drawn, for tests: the model drawn for each placement, by placement id.
    std::map<std::string, std::string> drawnModels() const;

    bool hasCasts() const override;
    void castKey(std::vector<double>&) const override;
    void drawCast(bool sun, RenderOrchestrator&, PaintParameters&, const shading::Mat4& toClip, double least) override;
    void uploadCasts(gfx::UploadPass&) override;
    void drawLights(RenderOrchestrator&, PaintParameters&, const shading::Mat4& toClip) override;
    void receive(gfx::Context&, const RenderShading&) override;

    struct Parsed;
    struct Model;
    struct Placement;

private:
    void transition(const TransitionParameters&) override {}
    void evaluate(const PropertyEvaluationParameters&) override;
    bool hasTransition() const override { return false; }
    bool hasCrossfade() const override { return false; }
    bool is3D() const override { return true; }

    const style::LandmarkLayer::Impl& impl() const;

    void publishBuildings();
    void gather(const TransformState&, const PaintParameters&, bool groundChanged);
    /// Stand the placements already gathered on new ground without regathering or re-running `findContained`.
    void restand(const PaintParameters&, bool bareChanged);
    Placement place(const landmarks::Landmark&, const PaintParameters&, bool detailed);
    /// Compute where `p` stands on the terrain; returns true if its origin, ground grid or elevation changed.
    bool stand(Placement& p, const PaintParameters&);
    /// The terrain's own heights before any fill, at one zoom; NaN until its tile is in
    double bareAt(const std::array<double, 2>& lngLat);
    void updateBare(const UpdateParameters&, const PaintParameters&);
    /// The ground a placed model was built on, once the detailed DEM under all its contacts has loaded
    std::optional<landmarks::ModelGround> knownGround(const landmarks::Landmark&, const Parsed&);
    /// Work out the terrain filled under a landmark, once its model and the bare ground round it have loaded
    void fill(const landmarks::Landmark&);
    /// Hand the fills to the carver, keeping those of landmarks that left the view
    void carveFills();
    void releaseCarver();
    /// Hand the lawns of the models drawn to the objects, when they change (the web's `reportSurfaces`)
    void publishGround();
    void showLeaving();
    /// Let the landmarks that left go once their buildings are back
    void linger(TimePoint now);
    void load(const std::string& file, TimePoint now, const std::shared_ptr<FileSource>&);
    bool ready(const std::string& file) const;
    const Model* drawnModel(const Placement&) const;
    void findContained();
    void report();
    /// Find what the models loaded so far cover, and report it
    void settle();
    void evict(TimePoint now);
    void uploadModels(gfx::Context&, bool cameraMoving = false);
    /// Builds the drawables of the landmarks shown: all of them when `full`, else those not built yet
    void build(gfx::Context&, bool full);
    /// Sets the glass drawables' priorities to the glass order, farthest first
    void rankGlass();
    void updateUniforms(gfx::Context&, const TransformState&, const PaintParameters&);
    void writeDrawables(gfx::Context&);

    gfx::ShaderProgramBasePtr shader;
    gfx::ShaderProgramBasePtr castShader;
    gfx::ShaderProgramBasePtr glowShader;
    gfx::ShaderProgramBasePtr poolShader;
    /// The pools its lamps and signs throw, drawn into the shading's lamplight
    std::shared_ptr<LayerGroupBase> lightsGroup;
    /// Clip units a mercator unit spans across and up the view, for the lamps' glows
    std::array<float, 2> billboard{0, 0};
    std::shared_ptr<gfx::Texture2D> white;
    std::shared_ptr<gfx::VertexVectorBase> corners;
    std::shared_ptr<gfx::IndexVectorBase> cornerIndices;

    /// Into the sun's depth, and from overhead into the occlusion
    std::array<std::shared_ptr<LayerGroupBase>, 2> castGroups;

    struct DrawItem {
        gfx::Drawable* drawable;
        std::size_t placement;
        std::size_t batch;
        enum class Kind { Main, Sun, Seed, Glow, Pool, LampGlow } kind;
        /// The batch's colours and emissions, as the drawable block carries them
        std::array<float, 128> materials;
        /// The landmark and model it was built for
        std::string key;
    };
    /// The next opaque drawable's priority
    gfx::DrawPriority opaquePriority = 0;
    std::vector<DrawItem> items;
    std::string builtKey;
    std::vector<std::size_t> glassOrder;

    std::map<CanonicalTileID, std::shared_ptr<const LandmarkBucket>> buckets;
    std::map<std::string, std::shared_ptr<Model>> models;
    std::vector<Placement> placements;
    /// Landmarks that have left, drawn until their buildings are back, and what is drawn: the placements, then those
    std::vector<Placement> leaving;
    std::vector<Placement> shown;
    TimePoint leftAt{};
    std::string gatheredKey;
    std::string groundKey;
    double gatherZoom = -1.0;
    double gatherZoomLow = -std::numeric_limits<double>::infinity();
    double gatherZoomHigh = std::numeric_limits<double>::infinity();
    bool gatherHasCarried = false;
    std::string placementsIdentity;
    uint64_t version = 0;
    uint64_t placementsVersion = 0;
    uint64_t modelVersion = 0;
    bool stale = true;
    bool castsChanged = true;
    RenderQuality quality = RenderQuality::High;
    bool moving = false;

    /// Building keys hidden, and the landmark each is hidden for; numbers are basemap ids, written `#<id>`.
    mln::unordered_map<std::string, std::string> hiddenFor;
    struct TileJudgementKey {
        std::size_t sourceLayerIndex = 0;
        CanonicalTileID tileID{0, 0, 0};
        const void* data = nullptr;
        bool operator==(const TileJudgementKey&) const = default;
    };
    struct TileJudgementKeyHash {
        std::size_t operator()(const TileJudgementKey& k) const noexcept {
            std::size_t seed = std::hash<CanonicalTileID>{}(k.tileID);
            util::hash_combine(seed, k.sourceLayerIndex);
            util::hash_combine(seed, reinterpret_cast<std::uintptr_t>(k.data));
            return seed;
        }
    };
    struct Judgement {
        mln::unordered_set<std::string> judged;
        mln::unordered_map<std::size_t, std::vector<std::string>> inside;
        /// Each feature's building key (`#id` or its `id`), read once for the tile's data
        std::optional<std::vector<std::optional<std::string>>> keys;
        /// First vertex (lng, lat) of each polygon feature, or NaN for non-polygons; cached on first near check
        std::optional<std::vector<std::array<float, 2>>> firstPoint;
    };
    mln::unordered_map<TileJudgementKey, Judgement, TileJudgementKeyHash> tileJudgements;
    std::string containedKey;
    /// What the last report read: the contained key, the models held and how many are parsed
    std::string reportedKey;
    std::vector<std::string> containedRefs;
    std::vector<uint64_t> containedIds;
    std::string replaced;
    std::map<landmarks::SourceLayer, std::set<std::string>> marked;
    std::vector<StateChange> changes;
    std::optional<TimePoint> holding;
    std::vector<std::string> credits;
    TimePoint evicted{};
    TimePoint lastGatherTime{};
    TimePoint lastCameraMoveTime{};
    bool cameraEverMoved = false;
    double lastCamLat = std::numeric_limits<double>::quiet_NaN();
    double lastCamLng = 0;
    double lastCamZoom = 0;
    double lastCamPitch = 0;
    double lastCamBearing = 0;
    bool gatherDeferred = false;
    bool containedDeferred = false;

    /// Fills the terrain under each flat-built landmark (the web's `TerrainCarver` owner `landmarks`)
    terrain::TerrainCarver* carver = nullptr;
    std::unique_ptr<terrain::GroundSampler> bare;
    std::string bareTemplate;
    uint64_t bareRevision = 0;
    uint64_t lastBareRevision = 0;
    uint64_t bareEpoch = 0;
    std::map<std::string, landmarks::ModelGround> grounds;
    /// Reusable scratch buffers for `stand` so restanding on new terrain makes no heap allocations.
    std::vector<double> groundHeights;
    std::vector<double> groundUnder;
    std::vector<double> groundContacts;
    /// By placement key, oldest first: the order `rememberedFills` drops them in
    std::vector<std::pair<std::string, terrain::GroundFill>> fills;
    /// Placement keys already evaluated for ground fill under the current bare DEM and needing none.
    mln::unordered_set<std::string> fillsChecked;
    std::string carvedKey;
    landmarks::GroundSurfaces* ground = nullptr;
    /// A fill waits on the bare ground round its landmark
    bool fillsPending = false;

    std::function<void()> invalidate;
    /// Held while the layer lives, for the replies of model loads
    std::shared_ptr<int> alive = std::make_shared<int>(0);
    landmarks::Flavor flavor;
    std::shared_ptr<const LandmarkOptions> flavorOptions;

    /// This frame's shading, when the map has one
    std::array<double, 16> frameCamera{};
    std::optional<shading::Mat4> sunLight;
    std::optional<shading::Mat4> lightsUV;
    gfx::Texture2DPtr sunTexture;
    gfx::Texture2DPtr lightsTexture;
    gfx::UniformBufferPtr shadingUBO;
    gfx::UniformBufferPtr ownShadingUBO;
    shaders::LandmarkPropsUBO props{};
};

} // namespace mln
