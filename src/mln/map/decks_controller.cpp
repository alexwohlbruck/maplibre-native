#include <mln/map/decks_controller.hpp>

#include <mln/decks/deck_labels.hpp>
#include <mln/decks/elevated_lines.hpp>
#include <mln/style/conversion_impl.hpp>
#include <mln/style/rapidjson_conversion.hpp>
#include <mln/util/rapidjson.hpp>
#include <mln/style/sources/geojson_source.hpp>
#include <mln/text/symbol_clip.hpp>
#include <mln/util/logging.hpp>
#include <mln/decks/flat_bridges.hpp>
#include <mln/style/layers/deck_layer.hpp>
#include <mln/style/style.hpp>
#include <mln/style/style_impl.hpp>
#include <mln/style/terrain.hpp>

#include <algorithm>

namespace mln {

void DecksController::setOptions(std::optional<DeckOptions> options_) {
    syncedRevision.reset();
    options = std::move(options_);
}

void DecksController::setRoute(const std::string& id, std::optional<DeckRoute> route) {
    layerStale = true;
    auto next = routes ? std::map<std::string, DeckRoute>(*routes) : std::map<std::string, DeckRoute>();
    if (route)
        next[id] = std::move(*route);
    else
        next.erase(id);
    routes = next.empty() ? nullptr : std::make_shared<const std::map<std::string, DeckRoute>>(std::move(next));
}

void DecksController::setTravelled(double metres) {
    layerStale = true;
    travelled = metres;
}

void DecksController::setRouteColors(std::optional<DeckRouteColors> colors) {
    layerStale = true;
    routeColors = std::move(colors);
}

void DecksController::setLabels(std::shared_ptr<const decks::DeckLabels> labels_) {
    syncedRevision.reset();
    labels = std::move(labels_);
}

std::optional<std::shared_ptr<const SymbolClip>> DecksController::takeSymbolClip() {
    return std::exchange(clipChange, std::nullopt);
}

void DecksController::clearLabels(style::Style& style) {
    for (const auto& id : raisedLabelLayers) {
        if (style.getLayer(id)) style.removeLayer(id);
    }
    raisedLabelLayers.clear();
    for (const auto sourceLayer : decks::raisedSourceLayers) {
        const auto id = decks::raisedSource(sourceLayer);
        if (style.getSource(id)) style.removeSource(id);
    }
    if (clipping) clipChange = std::shared_ptr<const SymbolClip>();
    clipping = false;
    labelsShown = nullptr;
}

void DecksController::syncLabels(style::Style& style) {
    if (!labels || !options || (labels->transportation.empty() && labels->transportationName.empty())) {
        if (labelsShown || !raisedLabelLayers.empty() || clipping) clearLabels(style);
        return;
    }
    const auto& labelSource = options->labelSourceID;
    std::erase_if(raisedLabelLayers, [&](const std::string& id) { return !style.getLayer(id); });
    for (const auto sourceLayer : decks::raisedSourceLayers) {
        const auto id = decks::raisedSource(sourceLayer);
        if (style.getSource(id)) continue;
        style.addSource(std::make_unique<style::GeoJSONSource>(id));
        labelsShown = nullptr;
    }
    // A copy of each label layer reading the raised stretches, each placement at the deck's height under it
    const auto layers = style.getLayers();
    for (std::size_t i = 0; i < layers.size(); i++) {
        auto* layer = layers[i];
        const std::string sourceLayer = layer->getSourceLayer();
        if (std::string_view(layer->getTypeInfo()->type) != "symbol" || layer->getSourceID() != labelSource ||
            std::ranges::find(decks::raisedSourceLayers, sourceLayer) == decks::raisedSourceLayers.end()) {
            continue;
        }
        const auto id = decks::raisedLayerId(layer->getID());
        if (auto* copy = style.getLayer(id)) {
            if (copy->getVisibility() != layer->getVisibility()) copy->setVisibility(layer->getVisibility());
            continue;
        }
        auto copy = layer->cloneOntoSource(id, decks::raisedSource(sourceLayer));
        JSDocument profile;
        profile.Parse<0>(R"(["get", "elevation"])");
        const JSValue* value = &profile;
        if (const auto error = copy->setProperty("symbol-elevation-profile", style::conversion::Convertible(value))) {
            Log::Warning(Event::Style, "Decks: could not raise " + layer->getID() + ": " + error->message);
            continue;
        }
        style.addLayer(std::move(copy), i + 1 < layers.size() ? std::optional(layers[i + 1]->getID()) : std::nullopt);
        raisedLabelLayers.insert(id);
    }
    if (labels == labelsShown) return;
    labelsShown = labels;
    const auto collection = [](const std::vector<decks::Feature>& features) {
        return GeoJSON{mapbox::feature::feature_collection<double>(features.begin(), features.end())};
    };
    for (const auto sourceLayer : decks::raisedSourceLayers) {
        auto* source = style.getSource(decks::raisedSource(sourceLayer));
        if (!source) continue;
        static_cast<style::GeoJSONSource&>(*source).setGeoJSON(
            collection(sourceLayer == "transportation" ? labels->transportation : labels->transportationName));
    }
    std::vector<std::string> flat;
    for (auto* layer : style.getLayers()) {
        if (std::string_view(layer->getTypeInfo()->type) == "symbol" &&
            std::ranges::find(decks::raisedSourceLayers, layer->getSourceLayer()) != decks::raisedSourceLayers.end()) {
            flat.push_back(layer->getID());
        }
    }
    clipChange = std::make_shared<const SymbolClip>(std::move(flat), Geometry<double>(labels->clip));
    clipping = true;
}

bool DecksController::sync(style::Style& style) {
    if (syncing) return false;
    // A camera update, new source data or paint leave the style's layers as the last sync did
    if (syncedRevision == style.impl->getStructureRevision()) {
        if (layerStale && drawing) {
            syncing = true;
            syncLayer(style, true);
            syncing = false;
        }
        layerStale = false;
        return false;
    }
    syncing = true;
    layerStale = false;
    const bool active = options && style.getTerrain() && style.getSource(options->detailSourceID);
    drawing = active;
    syncLayer(style, active);
    const bool lost = covered && !active;
    if (!active) covered = false;
    syncMuting(style, covered);
    decks::elevateLines(style, active, raisedLines);
    if (!covered) labels = nullptr;
    syncLabels(style);
    syncing = false;
    syncedRevision = style.impl->getStructureRevision();
    return lost;
}

void DecksController::onDecksChanged(style::Style& style, bool covered_) {
    covered = covered_ && style.getLayer(layerID);
    syncing = true;
    syncMuting(style, covered);
    syncing = false;
    syncedRevision.reset();
}

void DecksController::syncLayer(style::Style& style, bool active) {
    auto* existing = style.getLayer(layerID);
    if (existing && (!active || existing->getSourceID() != options->detailSourceID)) {
        style.removeLayer(layerID);
        existing = nullptr;
    }
    if (!active) return;

    const auto& palette = options->palette ? options->palette : style.impl->getDeckPalette();
    if (!existing) {
        auto layer = std::make_unique<style::DeckLayer>(layerID, options->detailSourceID);
        layer->setSourceLayer(options->deckSourceLayer);
        std::optional<std::string> before;
        if (!options->beforeLayerID.empty() && style.getLayer(options->beforeLayerID)) {
            before = options->beforeLayerID;
        } else if (const auto anchor = style.impl->getObjectAnchor()) {
            before = anchor;
        } else {
            const auto layers = style.getLayers();
            const auto symbol = std::ranges::find_if(
                layers, [](const style::Layer* l) { return std::string_view(l->getTypeInfo()->type) == "symbol"; });
            if (symbol != layers.end()) before = (*symbol)->getID();
        }
        style.addLayer(std::move(layer), before);
        existing = style.getLayer(layerID);
    }
    auto& layer = static_cast<style::DeckLayer&>(*existing);
    if (layer.getSourceLayer() != options->deckSourceLayer) layer.setSourceLayer(options->deckSourceLayer);
    layer.setDrawn(options->drawn);
    layer.setOpacity(options->opacity);
    layer.setHDRoads(options->hdRoads);
    auto colors = palette.value_or(DeckPalette::light());
    if (routeColors) {
        const auto rgb = [](const Color& c) {
            const float a = c.a > 0 ? c.a : 1;
            return std::array<float, 3>{c.r / a, c.g / a, c.b / a};
        };
        *colors.find("route") = rgb(routeColors->route);
        *colors.find("routeCasing") = rgb(routeColors->casing);
    }
    layer.setPalette(colors);
    layer.setRoutes(routes);
    layer.setLabelSourceID(options->labelSourceID);
    layer.setTravelled(travelled);
}

void DecksController::syncMuting(style::Style& style, bool cover) {
    std::erase_if(mutedBridges, [&](const std::string& id) { return !style.getLayer(id); });
    for (auto* layer : style.getLayers()) {
        if (!decks::isFlatBridge(layer->getID(), layer->getTypeInfo()->type, layer->getSourceLayer())) continue;
        const bool ours = mutedBridges.contains(layer->getID());
        if (cover && !ours && !layer->isMuted()) {
            layer->setMuted(true);
            mutedBridges.insert(layer->getID());
        } else if (!cover && ours) {
            layer->setMuted(false);
            mutedBridges.erase(layer->getID());
        }
    }
}

} // namespace mln
