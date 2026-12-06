#include <mln/map/decks_controller.hpp>

#include <mln/decks/flat_bridges.hpp>
#include <mln/style/layers/deck_layer.hpp>
#include <mln/style/style.hpp>
#include <mln/style/style_impl.hpp>
#include <mln/style/terrain.hpp>

#include <algorithm>

namespace mln {

void DecksController::setOptions(std::optional<DeckOptions> options_) {
    options = std::move(options_);
}

bool DecksController::sync(style::Style& style) {
    if (syncing) return false;
    syncing = true;
    const bool active = options && style.getTerrain() && style.getSource(options->detailSourceID);
    syncLayer(style, active);
    const bool lost = covered && !active;
    if (!active) covered = false;
    syncMuting(style, covered);
    syncing = false;
    return lost;
}

void DecksController::onDecksChanged(style::Style& style, bool covered_) {
    covered = covered_ && style.getLayer(layerID);
    syncing = true;
    syncMuting(style, covered);
    syncing = false;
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
    layer.setPalette(palette.value_or(DeckPalette::light()));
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
