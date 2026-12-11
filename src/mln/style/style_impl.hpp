#pragma once

#include <mln/map/decks.hpp>
#include <mln/actor/scheduler.hpp>
#include <mln/style/style.hpp>
#include <mln/style/transition_options.hpp>
#include <mln/style/observer.hpp>
#include <mln/style/source_observer.hpp>
#include <mln/style/layer_observer.hpp>
#include <mln/style/light_observer.hpp>
#include <mln/style/sky.hpp>
#include <mln/style/terrain_observer.hpp>
#include <mln/style/projection_observer.hpp>
#include <mln/sprite/sprite_loader_observer.hpp>
#include <mln/style/image.hpp>
#include <mln/style/source.hpp>
#include <mln/style/layer.hpp>
#include <mln/style/collection.hpp>

#include <mln/text/glyph.hpp>

#include <mln/map/camera.hpp>

#include <mln/util/noncopyable.hpp>
#include <mln/util/feature.hpp>
#include <mln/util/geo.hpp>

#include <memory>
#include <string>
#include <vector>
#include <unordered_map>

namespace mln {

class FileSource;
class AsyncRequest;
class SpriteLoader;

namespace style {

class Style::Impl : public SpriteLoaderObserver,
                    public SourceObserver,
                    public LayerObserver,
                    public LightObserver,
                    public TerrainObserver,
                    public ProjectionObserver,
                    public util::noncopyable {
public:
    Impl(std::shared_ptr<FileSource>, float pixelRatio, const TaggedScheduler& threadPool_);
    ~Impl() override;

    void loadJSON(const std::string&);
    void loadURL(const std::string&);

    /**
     * @brief Cancels any pending style request.
     *
     * This will cancel any in-progress style URL load. Has no effect if no
     * style load is in progress.
     */
    void cancelPendingRequest() noexcept;

    std::string getJSON() const;
    std::string getURL() const;

    void setObserver(Observer*);

    bool isLoaded() const;

    std::exception_ptr getLastError() const { return lastError; }

    std::vector<Source*> getSources();
    std::vector<const Source*> getSources() const;
    Source* getSource(const std::string& id) const;

    void addSource(std::unique_ptr<Source>);
    std::unique_ptr<Source> removeSource(const std::string& sourceID);

    std::vector<Layer*> getLayers();
    std::vector<const Layer*> getLayers() const;
    Layer* getLayer(const std::string& id) const;

    Layer* addLayer(std::unique_ptr<Layer>, const std::optional<std::string>& beforeLayerID = std::nullopt);
    std::unique_ptr<Layer> removeLayer(const std::string& layerID);

    std::string getName() const;
    CameraOptions getDefaultCamera() const;

    TransitionOptions getTransitionOptions() const;
    void setTransitionOptions(const TransitionOptions&);

    void setLight(std::unique_ptr<Light>);
    Light* getLight() const;

    void setTerrain(std::unique_ptr<Terrain>);
    Terrain* getTerrain() const;
    const std::optional<Sky>& getSky() const { return sky; }
    /// The deck palette the style's root metadata names, if any.
    const std::optional<DeckPalette>& getDeckPalette() const { return deckPalette; }
    /// The layer the root metadata puts the 3D objects under, while the style has it.
    std::optional<std::string> getObjectAnchor() const {
        return objectAnchor && getLayer(*objectAnchor) ? objectAnchor : std::nullopt;
    }
    void setProjection(std::unique_ptr<Projection>);
    Projection* getProjection() const;

    /// Set a global state property. A null value resets the property to the
    /// default defined in the style's root "state" property (or null).
    void setGlobalStateProperty(const std::string& property, const Value& value);
    GlobalStateMap getGlobalState() const;
    std::shared_ptr<const GlobalStateMap> getGlobalStateShared() const;

    /// Re-evaluate the visibility expressions of all layers against the
    /// current global state.
    void reevaluateLayerVisibilities();

    std::optional<Immutable<style::Image::Impl>> getImage(const std::string&) const;
    void addImage(std::unique_ptr<style::Image>);
    void removeImage(const std::string&);

    const std::string& getGlyphURL() const;
    std::shared_ptr<FontFaces> getFontFaces() const;

    using ImageImpls = std::vector<Immutable<Image::Impl>>;
    Immutable<ImageImpls> getImageImpls() const;
    Immutable<std::vector<Immutable<Source::Impl>>> getSourceImpls() const;
    Immutable<std::vector<Immutable<Layer::Impl>>> getLayerImpls() const;

    void dumpDebugLogs() const;
    bool areSpritesLoaded() const;

    bool mutated = false;
    bool loaded = false;

    /// Counts the style's changes.
    uint64_t getRevision() const { return revision; }
    /// Counts the changes to what the map's controllers read: the sources and layers held, their order, ids, sources,
    /// filters, zoom range, visibility and metadata, and the terrain. Not source data, paint or images, so a controller
    /// skips the updates those send.
    uint64_t getStructureRevision() const { return structureRevision; }
    /// How many times a layer has been looked up by id, each a scan of every layer
    uint64_t getLayerLookups() const { return layerLookups; }

private:
    void parse(const std::string&);
    /// A change to the style: a new revision, and an update of the map
    void changed();
    /// A change to source data, paint or images only, which leaves the structure revision as it was
    void contentChanged();
    uint64_t revision = 0;
    uint64_t structureRevision = 0;
    mutable uint64_t layerLookups = 0;

    std::shared_ptr<FileSource> fileSource;

    std::string url;
    std::string json;

    std::unique_ptr<AsyncRequest> styleRequest;
    std::unique_ptr<SpriteLoader> spriteLoader;

    std::string glyphURL;
    std::shared_ptr<FontFaces> fontFaces;
    Immutable<ImageImpls> images = makeMutable<ImageImpls>();
    CollectionWithPersistentOrder<Source> sources;
    Collection<Layer> layers;
    TransitionOptions transitionOptions;
    std::unique_ptr<Light> light;
    std::unique_ptr<Terrain> terrain;
    std::optional<Sky> sky;
    std::optional<DeckPalette> deckPalette;
    std::optional<std::string> objectAnchor;
    std::unique_ptr<Projection> projection;
    std::unordered_map<std::string, bool> spritesLoadingStatus;

    // Global state for the "global-state" expression. The map itself is
    // immutable and replaced wholesale on change so that it can be safely
    // shared across threads.
    std::shared_ptr<const GlobalStateMap> globalState = std::make_shared<const GlobalStateMap>();
    GlobalStateMap globalStateDefaults;

    // Defaults
    std::string name;
    CameraOptions defaultCamera;

    // SpriteLoaderObserver implementation.
    void onSpriteLoaded(std::optional<style::Sprite> sprite, std::vector<Immutable<style::Image::Impl>>) override;
    void onSpriteError(std::optional<style::Sprite> sprite, std::exception_ptr) override;
    void onSpriteRequested(const std::optional<style::Sprite>&) override;

    // SourceObserver implementation.
    void onSourceLoaded(Source&) override;
    void onSourceChanged(Source&) override;
    void onSourceError(Source&, std::exception_ptr) override;
    void onSourceDescriptionChanged(Source&) override;

    // LayerObserver implementation.
    void onLayerChanged(Layer&) override;

    // LightObserver implementation.
    void onLightChanged(const Light&) override;

    // TerrainObserver implementation.
    void onTerrainChanged(const Terrain&) override;

    // ProjectionObserver implementation.
    void onProjectionChanged(const Projection&) override;

    Observer nullObserver;
    Observer* observer = &nullObserver;

    std::exception_ptr lastError;
};

} // namespace style
} // namespace mln
