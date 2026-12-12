#pragma once

#include <mln/renderer/globe_depth_pass.hpp>
#include <mln/renderer/globe_sky_pass.hpp>
#include <mln/renderer/sky_pass.hpp>
#include <mln/renderer/vehicle_puck_pass.hpp>
#include <mln/renderer/render_shading.hpp>
#include <mln/renderer/layer_group.hpp>
#include <mln/actor/scheduler.hpp>
#include <mln/renderer/renderer.hpp>
#include <mln/renderer/render_source_observer.hpp>
#include <mln/landmarks/landmarks.hpp>
#include <mln/terrain/terrain_carver.hpp>
#include <mln/renderer/render_light.hpp>
#include <mln/renderer/texture_pool.hpp>
#include <mln/style/image.hpp>
#include <mln/style/source.hpp>
#include <mln/style/layer.hpp>
#include <mln/map/transform_state.hpp>
#include <mln/map/zoom_history.hpp>
#include <mln/text/cross_tile_symbol_index.hpp>
#include <mln/text/glyph_manager_observer.hpp>
#include <mln/renderer/image_manager_observer.hpp>
#include <mln/text/placement.hpp>
#include <mln/renderer/render_tree.hpp>

#include <map>
#include <memory>
#include <ranges>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace mln {
class ChangeRequest;
class RendererObserver;
class RenderSource;
class RenderTerrain;
class UpdateParameters;
class RenderStaticData;
class RenderedQueryOptions;
class SourceQueryOptions;
class GlyphManager;
class ImageManager;
class LayoutResourceManager;
class LineAtlas;
class PatternAtlas;
class CrossTileSymbolIndex;
class SymbolClip;
class RenderTree;
namespace decks {
class DeckSurfaceIndex;
class DeckLabelRaiser;
} // namespace decks

namespace gfx {
class ShaderRegistry;
class Drawable;
using DrawablePtr = std::shared_ptr<Drawable>;
class DynamicTextureAtlas;
using DynamicTextureAtlasPtr = std::shared_ptr<gfx::DynamicTextureAtlas>;
} // namespace gfx

namespace style {
class LayerProperties;
} // namespace style

using ImmutableLayer = Immutable<style::Layer::Impl>;

class RenderOrchestrator final : public GlyphManagerObserver, public ImageManagerObserver, public RenderSourceObserver {
public:
    RenderOrchestrator(bool backgroundLayerAsColor_,
                       TaggedScheduler& threadPool_,
                       const std::optional<std::string>& localFontFamily_);
    ~RenderOrchestrator() override;

    void enableAndroidEmulatorGoldfishMitigation(bool enable) { androidGoldfishMitigationEnabled = enable; }

    void markContextLost() { contextLost = true; };
    // TODO: Introduce RenderOrchestratorObserver.
    void setObserver(RendererObserver*);

    std::unique_ptr<RenderTree> createRenderTree(const std::shared_ptr<UpdateParameters>&, gfx::DynamicTextureAtlasPtr);

    std::vector<Feature> queryRenderedFeatures(const ScreenLineString&, const RenderedQueryOptions&) const;
    std::vector<Feature> querySourceFeatures(const std::string& sourceID, const SourceQueryOptions&) const;
    std::vector<Feature> queryShapeAnnotations(const ScreenLineString&) const;

    FeatureExtensionValue queryFeatureExtensions(const std::string& sourceID,
                                                 const Feature& feature,
                                                 const std::string& extension,
                                                 const std::string& extensionField,
                                                 const std::optional<std::map<std::string, Value>>& args) const;

    void setFeatureState(const std::string& sourceID,
                         const std::optional<std::string>& layerID,
                         const std::string& featureID,
                         const FeatureState& state);

    void getFeatureState(FeatureState& state,
                         const std::string& sourceID,
                         const std::optional<std::string>& layerID,
                         const std::string& featureID) const;

    void removeFeatureState(const std::string& sourceID,
                            const std::optional<std::string>& sourceLayerID,
                            const std::optional<std::string>& featureID,
                            const std::optional<std::string>& stateKey);

    void setTileCacheEnabled(bool);
    bool getTileCacheEnabled() const;
    void reduceMemoryUse();
    void dumpDebugLogs();
    void collectPlacedSymbolData(bool);
    const std::vector<PlacedSymbolData>& getPlacedSymbolsData() const;
    void clearData();

    void update(const std::shared_ptr<UpdateParameters>&);

    /// What is carved into the terrain's DEM tiles
    terrain::TerrainCarver& getTerrainCarver() { return terrainCarver; }
    landmarks::GroundSurfaces& getLandmarkGround() { return landmarkGround; }
    std::shared_ptr<const decks::DeckSurfaceIndex>& getDeckSurfaces() { return deckSurfaces; }

    bool addLayerGroup(LayerGroupBasePtr);
    bool removeLayerGroup(const LayerGroupBasePtr&);
    size_t numLayerGroups() const noexcept;
    void updateLayerIndex(LayerGroupBasePtr, int32_t newIndex);

    LayerGroupBase* getGlobeDepthLayerGroup() const { return globeDepthPass.getLayerGroup(); }
    GlobeSkyPass& getGlobeSkyPass() { return globeSkyPass; }
    SkyPass& getSkyPass() { return skyPass; }
    VehiclePuckPass& getVehiclePuckPass() { return vehiclePuckPass; }

    template <typename Func /* void(LayerGroupBase&) */>
    void visitLayerGroups(Func f) {
        for (auto& pair : layerGroupsByLayerIndex) {
            if (pair.second) {
                try {
                    f(*pair.second);
                } catch (...) {
                    observer->onRenderError(std::current_exception());
                }
            }
        }
    }

    template <typename Func /* void(LayerGroupBase&) */>
    void visitLayerGroupsReversed(Func f) {
        for (auto& rit : std::ranges::reverse_view(layerGroupsByLayerIndex)) {
            if (rit.second) {
                try {
                    f(*rit.second);
                } catch (...) {
                    observer->onRenderError(std::current_exception());
                }
            }
        }
    }

    void updateLayers(gfx::ShaderRegistry&,
                      gfx::Context&,
                      const TransformState&,
                      const std::shared_ptr<UpdateParameters>&,
                      const PaintParameters& paintParameters,
                      const RenderTree&,
                      const TexturePool& texturePool);

    void processChanges();
    /// Raises the label source's road names onto the decks drawn, telling the map when they change
    void raiseDeckLabels(const std::vector<LayerRenderItem>&, bool continuous, bool moving);
    bool hasDeferredDeckLabels() const { return deckLabelsDeferred; }

    bool addRenderTarget(RenderTargetPtr);
    bool removeRenderTarget(const RenderTargetPtr&);
    void addRenderTargets(const TexturePool& texturePool);

    template <typename Func /* void(RenderTarget&) */>
    void visitRenderTargets(Func f) {
        for (auto& renderTarget : renderTargets) {
            f(*renderTarget);
        }
    }

    void updateDebugLayerGroups(const RenderTree& renderTree, PaintParameters& parameters);

    template <typename Func /* void(LayerGroupBase&) */>
    void visitDebugLayerGroups(Func f) {
        for (auto& pair : debugLayerGroups) {
            if (pair.second) {
                f(*pair.second);
            }
        }
    }

    const ZoomHistory& getZoomHistory() const { return zoomHistory; }

    RenderSource* getRenderSource(const std::string& id) const;

    RenderTerrain* getRenderTerrain() const { return renderTerrain.get(); }
    RenderShading& getRenderShading() { return renderShading; }

    gfx::RenderingStats::FrameRenderedFeaturesMap&& moveFrameRenderedFeatures() {
        return std::move(frameRenderedFeatures);
    }

    /// The landmarks ask for their models in their update, after the render tree has judged the map loaded
    bool landmarksLoaded(bool updated = false) const;

private:
    bool isLoaded() const;
    bool hasTransitions(TimePoint) const;

    RenderLayer* getRenderLayer(const std::string& id);
    const RenderLayer* getRenderLayer(const std::string& id) const;

    void queryRenderedSymbols(std::unordered_map<std::string, std::vector<Feature>>& resultsByLayer,
                              const ScreenLineString& geometry,
                              const std::unordered_map<std::string, const RenderLayer*>& layers,
                              const RenderedQueryOptions& options) const;

    std::vector<Feature> queryRenderedFeatures(const ScreenLineString&,
                                               const RenderedQueryOptions&,
                                               const std::unordered_map<std::string, const RenderLayer*>&) const;

    // GlyphManagerObserver implementation.
    void onGlyphsLoaded(const FontStack&, const GlyphRange&) override;
    void onGlyphsError(const FontStack&, const GlyphRange&, std::exception_ptr) override;
    void onGlyphsRequested(const FontStack&, const GlyphRange&) override;
    // RenderSourceObserver implementation.
    void onTileChanged(RenderSource&, const OverscaledTileID&) override;
    void onTileError(RenderSource&, const OverscaledTileID&, std::exception_ptr) override;
    void onTileAction(RenderSource&, TileOperation, const OverscaledTileID&, const std::string&) override;
    void onSymbolError(RenderSource&, const std::string&) override;

    // ImageManagerObserver implementation
    void onStyleImageMissing(const std::string&, const std::function<void()>&) override;
    void onRemoveUnusedStyleImages(const std::vector<std::string>&) override;

    /// Move changes into the pending set, clearing the provided collection
    void addChanges(UniqueChangeRequestVec&);

    RendererObserver* observer;

    ZoomHistory zoomHistory;
    TransformState transformState;

    std::shared_ptr<GlyphManager> glyphManager;
    std::shared_ptr<ImageManager> imageManager;
    std::shared_ptr<LayoutResourceManager> layoutResourceManager;
    std::unique_ptr<LineAtlas> lineAtlas;
    std::unique_ptr<PatternAtlas> patternAtlas;

    Immutable<std::vector<Immutable<style::Image::Impl>>> imageImpls;
    Immutable<std::vector<Immutable<style::Source::Impl>>> sourceImpls;
    Immutable<std::vector<Immutable<style::Layer::Impl>>> layerImpls;

    // The style's global state as of the last update, used by "global-state" expressions.
    std::shared_ptr<const GlobalStateMap> globalState;

    std::unordered_map<std::string, std::unique_ptr<RenderSource>> renderSources;
    std::unordered_map<std::string, std::unique_ptr<RenderLayer>> renderLayers;
    /// Held while the orchestrator lives, so a landmark model arriving later only wakes a live renderer
    std::shared_ptr<int> wakeToken = std::make_shared<int>(0);
    /// Asks for a frame from any thread, on the render thread's own RunLoop where it has one
    std::function<void()> layerWake();
    std::vector<std::string> landmarkCredits;
    std::vector<std::string> meshCredits;
    RenderLight renderLight;
    std::unique_ptr<RenderTerrain> renderTerrain;
    RenderShading renderShading;
    terrain::TerrainCarver terrainCarver;
    landmarks::GroundSurfaces landmarkGround;
    std::shared_ptr<const decks::DeckSurfaceIndex> deckSurfaces;
    std::shared_ptr<decks::DeckLabelRaiser> deckLabels;
    bool deckLabelsRunning = false;
    bool deckLabelsDeferred = false;
    TimePoint lastCameraMoveTime{};
    bool cameraEverMoved = false;
    double lastCamLat = std::numeric_limits<double>::quiet_NaN();
    double lastCamLng = 0;
    double lastCamZoom = 0;
    double lastCamPitch = 0;
    double lastCamBearing = 0;
    bool gestureActiveFrame = false;

    CrossTileSymbolIndex crossTileSymbolIndex;
    PlacementController placementController;
    // What the last placement was made with: a change places again at once (Map::setSymbolClip,
    // Map::setIsolatedCollisionLayers)
    std::shared_ptr<const SymbolClip> placedSymbolClip;
    std::shared_ptr<const std::set<std::string>> placedIsolatedCollisionLayers;

    const bool backgroundLayerAsColor;
    bool contextLost = false;
    bool placedSymbolDataCollected = false;
    bool tileCacheEnabled = true;

    bool androidGoldfishMitigationEnabled{false};

    // Vectors with reserved capacity of layerImpls->size() to avoid
    // reallocation on each frame.
    std::vector<Immutable<style::LayerProperties>> filteredLayersForSource;
    RenderLayerReferences orderedLayers;
    RenderLayerReferences layersNeedPlacement;
    RenderLayerReferences layersFollowingPlacement;

    TaggedScheduler threadPool;
    /// Decodes the DEM tiles; started with the first raster-dem source
    std::optional<TaggedScheduler> terrainWorker;

    std::vector<std::unique_ptr<ChangeRequest>> pendingChanges;

    using LayerGroupMap = std::multimap<int32_t, LayerGroupBasePtr>;
    LayerGroupMap layerGroupsByLayerIndex;

    std::vector<RenderTargetPtr> renderTargets;
    RenderItem::DebugLayerGroupMap debugLayerGroups;
    GlobeDepthPass globeDepthPass;
    GlobeSkyPass globeSkyPass;
    SkyPass skyPass;
    VehiclePuckPass vehiclePuckPass;

    gfx::RenderingStats::FrameRenderedFeaturesMap frameRenderedFeatures;
};

} // namespace mln
