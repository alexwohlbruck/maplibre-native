#include <mln/map/objects_controller.hpp>

#include <mln/objects/models.hpp>
#include <mln/objects/object_specs.hpp>
#include <mln/style/layers/object_layer.hpp>
#include <mln/style/layers/object_layer_impl.hpp>
#include <mln/style/style.hpp>
#include <mln/style/style_impl.hpp>

#include <algorithm>
#include <algorithm>
#include <array>
#include <tuple>

namespace mln {

namespace {

/// The flat forms of the objects (the web's `OBJECT_FLAT_LAYERS`).
constexpr std::array<std::string_view, 3> flatLayers{"Trees", "Tree rows", "Street furniture"};

/// The zoom a source's tiles are first read from: its own specs', or the woods' for what they read of the others.
float minZoomOf(objects::ObjectSource source) {
    float zoom = 24;
    for (const auto& spec : objects::objectSpecs()) {
        if (spec.source == source) zoom = std::min(zoom, spec.minzoom);
    }
    return source == objects::ObjectSource::Furniture ? zoom : std::min(zoom, 14.0f);
}

std::optional<std::string> anchorOf(style::Style& style, const std::string& beforeLayerID) {
    if (!beforeLayerID.empty() && style.getLayer(beforeLayerID)) return beforeLayerID;
    if (const auto anchor = style.impl->getObjectAnchor()) return anchor;
    for (const auto* layer : style.getLayers()) {
        if (std::string_view(layer->getTypeInfo()->type) == "symbol") return layer->getID();
    }
    return std::nullopt;
}

} // namespace

void ObjectsController::setOptions(std::optional<ObjectOptions> options_) {
    syncedRevision.reset();
    if (options_ && options_->models && (!library || library->getPack() != options_->models)) {
        library = std::make_shared<const objects::ModelLibrary>(options_->models);
    }
    if (!options_ || !options_->models) library.reset();
    options = std::move(options_);
}

void ObjectsController::sync(style::Style& style) {
    // A camera update leaves the style as the last sync did
    if (syncing || syncedRevision == style.impl->getStructureRevision()) return;
    syncing = true;
    // Fed in this order, so the detail layer, which draws, is updated last and gathers what the others fed this frame.
    const std::array<std::tuple<const char*, objects::ObjectSource, std::string>, 3> roles{{
        {furnitureLayerID, objects::ObjectSource::Furniture, options ? options->furnitureSourceID : ""},
        {basemapLayerID, objects::ObjectSource::Basemap, options ? options->basemapSourceID : ""},
        {detailLayerID, objects::ObjectSource::Detail, options ? options->detailSourceID : ""},
    }};
    std::vector<std::string> wanted;
    for (const auto& [id, role, sourceID] : roles) {
        if (options && library && !sourceID.empty() && style.getSource(sourceID)) wanted.push_back(id);
    }
    const bool active = !wanted.empty();
    bool rebuilt = false;
    if (wanted != present) {
        for (const auto& id : present) {
            if (style.getLayer(id)) style.removeLayer(id);
        }
        present = wanted;
        scene = std::make_shared<objects::ObjectScene>();
        rebuilt = true;
    }
    for (const auto& [id, role, sourceID] : roles) {
        if (std::ranges::find(wanted, std::string(id)) == wanted.end()) continue;
        auto* existing = style.getLayer(id);
        if (existing && existing->getSourceID() != sourceID) {
            style.removeLayer(id);
            existing = nullptr;
        }
        if (!existing || rebuilt) {
            if (existing) style.removeLayer(id);
            auto layer = std::make_unique<style::ObjectLayer>(id, sourceID);
            layer->setMinZoom(minZoomOf(role));
            layer->change([&](style::ObjectLayer::Impl& impl) { impl.role = role; });
            style.addLayer(std::move(layer), anchorOf(style, options->beforeLayerID));
            existing = style.getLayer(id);
        }
        static_cast<style::ObjectLayer&>(*existing).change([&](style::ObjectLayer::Impl& impl) {
            impl.role = role;
            impl.models = library;
            impl.dark = options->dark;
            impl.seasons = options->seasons;
            impl.year = options->year;
            impl.opacity = options->opacity;
            impl.reducedMotion = options->reducedMotion;
            impl.scene = scene;
            impl.draws = id == wanted.back();
        });
    }

    std::erase_if(muted, [&](const std::string& id) { return !style.getLayer(id); });
    for (const auto name : flatLayers) {
        auto* layer = style.getLayer(std::string(name));
        if (!layer) continue;
        const bool ours = muted.contains(layer->getID());
        if (active && !ours && !layer->isMuted()) {
            layer->setMuted(true);
            muted.insert(layer->getID());
        } else if (!active && ours) {
            layer->setMuted(false);
            muted.erase(layer->getID());
        }
    }
    syncing = false;
    syncedRevision = style.impl->getStructureRevision();
}

} // namespace mln
