#pragma once

#include <mln/decks/deck_surface_index.hpp>
#include <mln/decks/mesh_file.hpp>
#include <mln/terrain/ground_sampler.hpp>
#include <mln/decks/tile_pieces.hpp>
#include <mln/gfx/drawable.hpp>
#include <mln/renderer/render_layer.hpp>
#include <mln/renderer/render_shading.hpp>
#include <mln/shaders/deck_layer_ubo.hpp>
#include <mln/style/layers/deck_layer_impl.hpp>
#include <mln/tile/tile_id.hpp>
#include <mln/util/chrono.hpp>

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <string>
#include <vector>
#include <limits>

namespace mln {

namespace terrain {
class TerrainCarver;
} // namespace terrain

/// Draws a `parchment-decks` layer: picks the detail tiles whose pieces draw, holds parents until their children's
/// pieces stand in for them, decides whether the decks cover the flat bridges, keeps meshes within a GPU budget and
/// uploads them a few megabytes a frame.
class RenderDeckLayer final : public RenderLayer, public ShadingCaster {
public:
    explicit RenderDeckLayer(Immutable<style::DeckLayer::Impl>);
    ~RenderDeckLayer() override;

    /// What the map is told: the decks drawn changed (`version`), or whether they cover.
    struct Change {
        uint64_t version;
        bool covered;
        /// The decks drawn as things stand on them, when they changed; null while they don't cover.
        std::optional<std::shared_ptr<const decks::DeckSurfaceIndex>> surfaces;
        /// The stretches of each route laid, when they were laid again.
        std::optional<std::map<std::string, std::vector<DeckRouteSpan>>> laid;
        /// Whether the decks drawn or their cover changed, rather than only the routes laid.
        bool decks = true;
    };
    /// The change since it was last taken, if any.
    std::optional<Change> takeChange();
    /// Pieces wait for upload, so another frame is wanted.
    bool hasPendingWork() const { return pending; }

    bool is3D() const override { return true; }

    /// Gives back the ground the decks carved and drops what they drew.
    void release();
    void setInvalidate(std::function<void()> fn) { invalidate = std::move(fn); }

    // ShadingCaster: the decks drawn cast into the sun's map, and take its shadow and the ground's occlusion
    bool hasCasts() const override;
    void castKey(std::vector<double>&) const override;
    void drawCast(bool sun, RenderOrchestrator&, PaintParameters&, const shading::Mat4& toClip, double least) override;
    void uploadCasts(gfx::UploadPass&) override;
    void receive(gfx::Context&, const RenderShading&) override;

private:
    struct Part {
        uint8_t zoom = 0;
        uint64_t sequence = 0;
        std::shared_ptr<const decks::TilePieces> owner;
        const decks::DeckMesh* mesh = nullptr;
        decks::Bounds extent{};
        double perUnit = 1.0;
        std::size_t bytes = 0;
        std::vector<util::SimpleIdentity> drawables;
        std::vector<util::SimpleIdentity> casts;
        bool frameActive = false;
        std::array<float, 16> frameMatrix{};
        std::array<float, 3> frameEye{};
        float framePerMetre0 = 0.0f;
        std::array<float, 16> frameSunLight{};
        std::array<float, 16> frameOcclusionUV{};
    };
    struct TileEntry {
        std::shared_ptr<const decks::TilePieces> pieces;
        std::vector<std::string> missing;
        std::vector<std::string> pieceIDs;
    };

    void transition(const TransitionParameters&) override {}
    void evaluate(const PropertyEvaluationParameters&) override;
    bool hasTransition() const override { return false; }
    bool hasCrossfade() const override { return false; }
    void prepare(const LayerPrepareParameters&) override;
    void update(gfx::ShaderRegistry&,
                gfx::Context&,
                const TransformState&,
                const std::shared_ptr<UpdateParameters>&,
                const PaintParameters&,
                const RenderTree&,
                UniqueChangeRequestVec&) override;
    std::size_t removeAllDrawables() override;
    void layerRemoved(UniqueChangeRequestVec&) override;

    void rebuildSurfaces(const std::vector<std::string>& resident, double exaggeration);
    void rebuildRoute(gfx::Context&);
    void carve(const UpdateParameters&, const PaintParameters&);
    void removeRoute();

    bool uploadPart(gfx::Context&, Part&);
    void evict(const std::string& id);

    const style::DeckLayer::Impl& impl() const;

    gfx::ShaderProgramBasePtr shader;
    std::map<CanonicalTileID, TileEntry> tiles;
    std::set<CanonicalTileID> drawnTiles;
    std::unordered_map<std::string, Part> parts;
    std::unordered_map<util::SimpleIdentity, Part*> drawableOwners;
    std::unordered_map<util::SimpleIdentity, Part*> castOwners;
    std::size_t residentBytes = 0;
    uint64_t sequence = 0;
    bool sourceLoaded = false;
    bool still = false;
    bool covered = false;
    bool pending = false;
    std::size_t displayedHash = 0;
    bool hasDisplayed = false;
    bool surfacesDeferred = false;
    uint64_t version = 0;
    std::optional<Change> change;

    /// What the drawn decks hand out as things stand on them, and the parts it holds.
    std::shared_ptr<const decks::DeckSurfaceIndex> surfaces;
    std::vector<std::string> surfaceParts;

    /// The routes laid over the decks, as of `routesFor` and the decks `routeVersion`.
    style::DeckLayer::Routes routesFor;
    uint64_t routeVersion = 0;
    std::vector<util::SimpleIdentity> routeDrawables;
    decks::Point routeOrigin{};

    /// The terrain carver the roofed decks and beds carve with, and the natural ground the beds ease down to.
    terrain::TerrainCarver* carver = nullptr;
    std::unique_ptr<terrain::GroundSampler> bedGround;
    std::string bedTemplate;
    uint64_t bedRevision = 0;
    std::string carvedKey;
    bool carveDeferred = false;
    TimePoint lastCameraMoveTime{};
    bool cameraEverMoved = false;
    double lastCamLat = std::numeric_limits<double>::quiet_NaN();
    double lastCamLng = 0;
    double lastCamZoom = 0;
    double lastCamPitch = 0;
    double lastCamBearing = 0;
    std::function<void()> invalidate;

    /// The sun's shadow casts, one per part, and what the last frame's receivers were handed.
    gfx::ShaderProgramBasePtr castShader;
    LayerGroupBasePtr castGroup;
    bool casting = false;
    double castExaggeration = 1;
    shaders::DeckDrawableUBO routeUBO{};
    bool routeFrameActive = false;
    shaders::DeckPropsUBO props{};
};

} // namespace mln
