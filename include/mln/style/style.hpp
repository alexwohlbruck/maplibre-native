#pragma once

#include <mln/actor/scheduler.hpp>
#include <mln/map/camera.hpp>
#include <mln/style/image.hpp>
#include <mln/style/transition_options.hpp>
#include <mln/util/expected.hpp>
#include <mln/util/feature.hpp>
#include <mln/util/geo.hpp>
#include <mln/util/immutable.hpp>

#include <string>
#include <vector>
#include <memory>

namespace mln {

class FileSource;

namespace style {

class Light;
class Terrain;
class Projection;
class Source;
class Layer;

class Style {
public:
    Style(std::shared_ptr<FileSource>, float pixelRatio, const TaggedScheduler& threadPool_);
    ~Style();

    void loadJSON(const std::string&);
    void loadURL(const std::string&);

    std::string getJSON() const;
    std::string getURL() const;

    /// False while a style passed to loadJSON/loadURL is still being fetched or parsed.
    bool isLoaded() const;

    // Defaults
    std::string getName() const;
    CameraOptions getDefaultCamera() const;

    // TransitionOptions
    TransitionOptions getTransitionOptions() const;
    void setTransitionOptions(const TransitionOptions&);

    // Light
    Light* getLight();
    const Light* getLight() const;

    void setLight(std::unique_ptr<Light>);

    // Terrain
    Terrain* getTerrain();
    const Terrain* getTerrain() const;

    void setTerrain(std::unique_ptr<Terrain>);

    // Projection
    Projection* getProjection();
    const Projection* getProjection() const;

    void setProjection(std::unique_ptr<Projection>);
    // Global state, used by the "global-state" expression.
    // Setting a null value resets the property to the default defined in the
    // style's root "state" property (or null if there is none).
    GlobalStateMap getGlobalState() const;
    /// Throws if the style has not finished loading.
    void setGlobalStateProperty(const std::string& name, const Value& value);

    // Images
    std::optional<Image> getImage(const std::string&) const;
    void addImage(std::unique_ptr<Image>);
    void removeImage(const std::string&);

    // Sources
    std::vector<Source*> getSources();
    std::vector<const Source*> getSources() const;

    Source* getSource(const std::string&);
    const Source* getSource(const std::string&) const;

    void addSource(std::unique_ptr<Source>);
    std::unique_ptr<Source> removeSource(const std::string& sourceID);

    /// Adds a source from its style-spec JSON, parsed exactly as an entry of a style's `sources`.
    /// Returns the source, or why it was not added; never throws.
    expected<Source*, std::string> addSourceFromJSON(const std::string& sourceID, const std::string& json);

    // Layers
    std::vector<Layer*> getLayers();
    std::vector<const Layer*> getLayers() const;

    Layer* getLayer(const std::string&);
    const Layer* getLayer(const std::string&) const;

    void addLayer(std::unique_ptr<Layer>, const std::optional<std::string>& beforeLayerID = std::nullopt);
    std::unique_ptr<Layer> removeLayer(const std::string& layerID);

    /// Adds a layer from its style-spec JSON, parsed exactly as an entry of a style's `layers`, drawn below
    /// `beforeLayerID` or on top. A `source` object is added as a source named after the layer, as GL JS does.
    /// Returns the layer, or why it was not added (nothing is added then); never throws.
    expected<Layer*, std::string> addLayerFromJSON(const std::string& json,
                                                   const std::optional<std::string>& beforeLayerID = std::nullopt);

    /// Sets the `paint` and `layout` properties, `filter`, `minzoom`, `maxzoom` and `metadata` given in a layer's
    /// style-spec JSON on an existing layer; anything not given keeps its value, and null resets it to the default.
    /// All or nothing: returns why nothing was set; never throws.
    std::optional<std::string> setLayerPropertiesFromJSON(const std::string& layerID, const std::string& json);

    // Private implementation
    class Impl;
    const std::unique_ptr<Impl> impl;
};

} // namespace style
} // namespace mln
