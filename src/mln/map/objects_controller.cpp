#include <mln/map/objects_controller.hpp>

#include <mln/objects/models.hpp>
#include <mln/objects/object_specs.hpp>
#include <mln/style/layers/object_layer.hpp>
#include <mln/style/layers/object_layer_impl.hpp>
#include <mln/style/style.hpp>
#include <mln/style/style_impl.hpp>

#include <algorithm>
#include <array>

namespace mln {

namespace {

/// The flat forms of the objects (the web's `OBJECT_FLAT_LAYERS`).
constexpr std::array<std::string_view, 3> flatLayers{"Trees", "Tree rows", "Street furniture"};

float minZoomOf(objects::ObjectSource source) {
    float zoom = 24;
    for (const auto& spec : objects::objectSpecs()) {
        if (spec.source == source) zoom = std::min(zoom, spec.minzoom);
    }
    return zoom;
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
    if (options_ && options_->models && (!library || library->getPack() != options_->models)) {
        library = std::make_shared<const objects::ModelLibrary>(options_->models);
    }
    if (!options_ || !options_->models) library.reset();
    options = std::move(options_);
}

void ObjectsController::sync(style::Style& style) {
    if (syncing) return;
    syncing = true;
    bool active = false;
    const std::array<std::tuple<const char*, objects::ObjectSource, std::string>, 2> roles{{
        {detailLayerID, objects::ObjectSource::Detail, options ? options->detailSourceID : ""},
        {furnitureLayerID, objects::ObjectSource::Furniture, options ? options->furnitureSourceID : ""},
    }};
    for (const auto& [id, role, sourceID] : roles) {
        const bool wanted = options && library && !sourceID.empty() && style.getSource(sourceID);
        auto* existing = style.getLayer(id);
        if (existing && (!wanted || existing->getSourceID() != sourceID)) {
            style.removeLayer(id);
            existing = nullptr;
        }
        if (!wanted) continue;
        active = true;
        if (!existing) {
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
}

} // namespace mln
