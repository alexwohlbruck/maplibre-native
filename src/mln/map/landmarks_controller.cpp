#include <mln/map/landmarks_controller.hpp>

#include <mln/style/layers/landmark_layer.hpp>
#include <mln/style/layers/landmark_layer_impl.hpp>
#include <mln/style/sources/tile_source_impl.hpp>
#include <mln/style/sources/vector_source.hpp>
#include <mln/style/style.hpp>
#include <mln/style/style_impl.hpp>

#include <algorithm>
#include <set>

namespace mln {

namespace {

/// The source-layers a landmark takes features out of (the web's `REPLACEABLE_SOURCE_LAYERS`), and those searched by
/// footprint: not the coaster tracks, which go by ref alone.
constexpr std::array<std::string_view, 3> replaceableLayers{"building", "buildings_3d", "coaster_tracks"};
constexpr std::array<std::string_view, 2> buildingLayers{"building", "buildings_3d"};

std::optional<std::string> anchorOf(style::Style& style, const std::string& beforeLayerID) {
    if (!beforeLayerID.empty() && style.getLayer(beforeLayerID)) return beforeLayerID;
    if (const auto anchor = style.impl->getObjectAnchor()) return anchor;
    for (const auto* layer : style.getLayers()) {
        if (std::string_view(layer->getTypeInfo()->type) == "symbol") return layer->getID();
    }
    return std::nullopt;
}

/// Barrelman serves the models beside the placement tiles: `<tiles up to /{z}>/models/{file}`.
std::string modelURLOf(const style::Source& source) {
    if (source.getType() != style::SourceType::Vector) return {};
    const auto& tileSource = static_cast<const style::TileSource&>(source);
    const Tileset* tileset = nullptr;
    if (tileSource.getURLOrTileset().is<Tileset>()) {
        tileset = &tileSource.getURLOrTileset().get<Tileset>();
    } else if (tileSource.impl().tileset) {
        tileset = &*tileSource.impl().tileset;
    }
    if (!tileset || tileset->tiles.empty()) return {};
    const auto& tiles = tileset->tiles.front();
    const auto cut = tiles.find("/{z}");
    return cut == std::string::npos ? std::string{} : tiles.substr(0, cut) + "/models/{file}";
}

} // namespace

void LandmarksController::setOptions(std::optional<LandmarkOptions> options_) {
    syncedRevision.reset();
    options = std::move(options_);
    resolved.reset();
}

bool LandmarksController::setCredits(const std::vector<std::string>& credits_) {
    if (credits_ == credits) return false;
    credits = credits_;
    return true;
}

void LandmarksController::sync(style::Style& style) {
    // A camera update leaves the style as the last sync did
    if (syncing || syncedRevision == style.impl->getStructureRevision()) return;
    syncing = true;
    const auto* source = options ? style.getSource(options->sourceID) : nullptr;
    std::vector<landmarks::SourceLayer> buildings, replaceable;
    if (source) {
        std::set<landmarks::SourceLayer> seenBuildings, seenReplaceable;
        for (const auto* layer : style.getLayers()) {
            if (std::string_view(layer->getTypeInfo()->type) == "parchment-landmarks") continue;
            const auto& sourceLayer = layer->getSourceLayer();
            const landmarks::SourceLayer key{layer->getSourceID(), sourceLayer};
            if (std::ranges::find(replaceableLayers, sourceLayer) != replaceableLayers.end() &&
                seenReplaceable.insert(key).second) {
                replaceable.push_back(key);
            }
            if (std::ranges::find(buildingLayers, sourceLayer) != buildingLayers.end() &&
                seenBuildings.insert(key).second) {
                buildings.push_back(key);
            }
        }
    }
    std::vector<std::string> wanted;
    if (source) {
        for (std::size_t i = 0; i < buildings.size(); i++) wanted.push_back(buildingsLayerPrefix + std::to_string(i));
        wanted.emplace_back(layerID);
    }
    if (wanted != present) {
        for (const auto& id : present) {
            if (style.getLayer(id)) style.removeLayer(id);
        }
        present = wanted;
        scene = std::make_shared<landmarks::LandmarkScene>();
    }
    if (!source) {
        syncing = false;
        syncedRevision = style.impl->getStructureRevision();
        return;
    }
    if (!resolved || (options->modelURL.empty() && resolved->modelURL.empty())) {
        auto full = std::make_shared<LandmarkOptions>(*options);
        if (full->modelURL.empty()) full->modelURL = modelURLOf(*source);
        resolved = std::move(full);
    }
    const auto anchor = anchorOf(style, options->beforeLayerID);
    for (std::size_t i = 0; i < wanted.size(); i++) {
        const auto& id = wanted[i];
        const bool draws = id == layerID;
        const auto& sourceID = draws ? options->sourceID : buildings[i].first;
        const auto& sourceLayer = draws ? options->sourceLayer : buildings[i].second;
        auto* existing = style.getLayer(id);
        if (existing && (existing->getSourceID() != sourceID || existing->getSourceLayer() != sourceLayer)) {
            style.removeLayer(id);
            existing = nullptr;
        }
        if (!existing) {
            auto layer = std::make_unique<style::LandmarkLayer>(id, sourceID);
            layer->setSourceLayer(sourceLayer);
            layer->change([&](style::LandmarkLayer::Impl& impl) {
                impl.role = draws ? landmarks::LandmarkRole::Placements : landmarks::LandmarkRole::Buildings;
            });
            // The building layers go first, so they publish their tiles before the drawing one reads them.
            const auto before = draws ? anchor : std::optional<std::string>(style.getLayer(layerID) ? layerID : anchor);
            style.addLayer(std::move(layer), before);
            existing = style.getLayer(id);
        }
        static_cast<style::LandmarkLayer&>(*existing).change([&](style::LandmarkLayer::Impl& impl) {
            impl.role = draws ? landmarks::LandmarkRole::Placements : landmarks::LandmarkRole::Buildings;
            impl.options = resolved;
            impl.scene = scene;
            impl.replaceable = draws ? replaceable : std::vector<landmarks::SourceLayer>{};
            impl.buildings = draws ? buildings : std::vector<landmarks::SourceLayer>{};
        });
    }
    syncing = false;
    syncedRevision = style.impl->getStructureRevision();
}

} // namespace mln
