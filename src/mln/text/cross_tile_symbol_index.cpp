#include <mln/text/cross_tile_symbol_index.hpp>

#include <mln/layout/symbol_instance.hpp>
#include <mln/map/tile_projector.hpp>
#include <mln/renderer/buckets/symbol_bucket.hpp>
#include <mln/renderer/render_terrain.hpp>
#include <mln/renderer/render_tile.hpp>
#include <mln/util/projection.hpp>

#include <numbers>
#include <mln/tile/tile.hpp>
#include <mln/util/instrumentation.hpp>

#include <algorithm>

namespace mln {

TileLayerIndex::TileLayerIndex(OverscaledTileID coord_,
                               std::vector<SymbolInstance>& symbolInstances,
                               uint32_t bucketInstanceId_,
                               std::string bucketLeaderId_)
    : coord(coord_),
      bucketInstanceId(bucketInstanceId_),
      bucketLeaderId(std::move(bucketLeaderId_)) {
    for (const SymbolInstance& symbolInstance : symbolInstances) {
        if (!symbolInstance.check(SYM_GUARD_LOC) ||
            symbolInstance.getCrossTileID() == SymbolInstance::invalidCrossTileID) {
            continue;
        }
        indexedSymbolInstances[symbolInstance.getKey()].emplace_back(symbolInstance.getCrossTileID(),
                                                                     getScaledCoordinates(symbolInstance, coord));
    }
}

Point<int64_t> TileLayerIndex::getScaledCoordinates(const SymbolInstance& symbolInstance,
                                                    const OverscaledTileID& childTileCoord) const {
    // Round anchor positions to roughly 4 pixel grid
    const double roundingFactor = 512.0 / util::EXTENT / 2.0;
    const double scale = roundingFactor / std::pow(2, childTileCoord.canonical.z - coord.canonical.z);
    return {static_cast<int64_t>(
                std::floor((childTileCoord.canonical.x * util::EXTENT + symbolInstance.getAnchor().point.x) * scale)),
            static_cast<int64_t>(
                std::floor((childTileCoord.canonical.y * util::EXTENT + symbolInstance.getAnchor().point.y) * scale))};
}

void TileLayerIndex::findMatches(SymbolBucket& bucket,
                                 const OverscaledTileID& newCoord,
                                 mln::unordered_set<uint32_t>& zoomCrossTileIDs) const {
    auto& symbolInstances = bucket.symbolInstances;
    float tolerance = coord.canonical.z < newCoord.canonical.z
                          ? 1.0f
                          : static_cast<float>(std::pow(2, coord.canonical.z - newCoord.canonical.z));

    if (bucket.bucketLeaderID != bucketLeaderId) return;

    for (auto& symbolInstance : symbolInstances) {
        if (symbolInstance.getCrossTileID() || !symbolInstance.check(SYM_GUARD_LOC)) {
            // already has a match, skip
            continue;
        }

        auto it = indexedSymbolInstances.find(symbolInstance.getKey());
        if (it == indexedSymbolInstances.end()) {
            // No symbol with this key in this bucket
            continue;
        }

        auto scaledSymbolCoord = getScaledCoordinates(symbolInstance, newCoord);

        for (const IndexedSymbolInstance& thisTileSymbol : it->second) {
            // Return any symbol with the same keys whose coordinates are within
            // 1 grid unit. (with a 4px grid, this covers a 12px by 12px area)
            if (std::abs(thisTileSymbol.coord.x - scaledSymbolCoord.x) <= tolerance &&
                std::abs(thisTileSymbol.coord.y - scaledSymbolCoord.y) <= tolerance &&
                !zoomCrossTileIDs.contains(thisTileSymbol.crossTileID)) {
                // Once we've marked ourselves duplicate against this parent
                // symbol, don't let any other symbols at the same zoom level
                // duplicate against the same parent (see issue #10844)
                zoomCrossTileIDs.insert(thisTileSymbol.crossTileID);
                symbolInstance.setCrossTileID(thisTileSymbol.crossTileID);
                break;
            }
        }
    }
}

CrossTileSymbolLayerIndex::CrossTileSymbolLayerIndex(uint32_t& maxCrossTileID_)
    : maxCrossTileID(maxCrossTileID_) {}

/*
 * Sometimes when a user pans across the antimeridian the longitude value gets
 * wrapped. To prevent labels from flashing out and in we adjust the tileID
 * values in the indexes so that they match the new wrapped version of the map.
 */
void CrossTileSymbolLayerIndex::handleWrapJump(float newLng) {
    const auto wrapDelta = static_cast<int>(std::round((newLng - lng) / 360.0f));
    if (wrapDelta != 0) {
        std::map<uint8_t, std::map<OverscaledTileID, TileLayerIndex>> newIndexes;
        for (auto& zoomIndex : indexes) {
            std::map<OverscaledTileID, TileLayerIndex> newZoomIndex;
            for (auto& index : zoomIndex.second) {
                // change the tileID's wrap and move its index
                index.second.coord = index.second.coord.unwrapTo(index.second.coord.wrap + wrapDelta);
                newZoomIndex.emplace(index.second.coord, std::move(index.second));
            }
            newIndexes.emplace(zoomIndex.first, std::move(newZoomIndex));
        }

        indexes = std::move(newIndexes);
    }

    lng = newLng;
}

namespace {

// On terrain the point is lifted to the ground under it: at sea level, ground high above it near
// the camera projects far below where it is drawn, and its labels were dropped while on screen.
bool isInVewport(const TileProjector& projector, const Point<float>& point, double elevation) {
    const auto projected = projector.projectAsDrawn({point.x, point.y}, elevation);
    const auto& p = projected.point;

    // buffer covers area of the next zoom level (current zoom - 1 covered area).
    constexpr double buffer = 1.0;
    constexpr double edge = 1.0 + buffer;
    return !projected.occluded && (p.x > -edge && p.y > -edge && p.x < edge && p.y < edge);
}

} // namespace

SymbolIndexView SymbolIndexView::of(const TransformState& state, uint64_t elevationKey) {
    const auto center = Projection::project(state.getLatLng(), 0);
    return {.x = center.x / util::tileSize_D,
            .y = center.y / util::tileSize_D,
            .zoom = state.getZoom(),
            .bearing = state.getBearing(),
            .pitch = state.getPitch(),
            .elevation = elevationKey};
}

bool SymbolIndexView::closeTo(const SymbolIndexView& other, const TransformState& state) const {
    const double worldSize = util::tileSize_D * std::exp2(zoom);
    const auto size = state.getSize();
    constexpr double turn = 3 * std::numbers::pi / 180;
    // Viewport test keeps a 2x margin (`edge = 2.0`, 1 full zoom out). Zooming in shrinks the
    // viewport so nothing new enters; zooming out has headroom well past 0.35 zoom levels.
    const double zoomDelta = other.zoom - zoom;
    const bool zoomClose = zoomDelta >= 0.0 ? zoomDelta < 1.0 : -zoomDelta < 0.35;
    return elevation == other.elevation && zoomClose && std::abs(bearing - other.bearing) < turn &&
           std::abs(pitch - other.pitch) < turn && std::abs(x - other.x) * worldSize < size.width / 4.0 &&
           std::abs(y - other.y) * worldSize < size.height / 4.0;
}

bool CrossTileSymbolLayerIndex::addBucket(const OverscaledTileID& tileID,
                                          const TileProjector& projector,
                                          SymbolBucket& bucket,
                                          const SymbolElevationFn* getElevation) {
    auto& thisZoomIndexes = indexes[tileID.overscaledZ];
    auto previousIndex = thisZoomIndexes.find(tileID);
    if (previousIndex == thisZoomIndexes.end()) {
        // The globe moves a loaded tile to another wrap instead of loading it again: same bucket, same symbols.
        const auto moved = std::ranges::find_if(thisZoomIndexes, [&](const auto& entry) {
            return entry.second.bucketInstanceId == bucket.bucketInstanceId &&
                   entry.first.canonical == tileID.canonical;
        });
        if (moved != thisZoomIndexes.end()) {
            auto node = thisZoomIndexes.extract(moved);
            node.key() = tileID;
            node.mapped().coord = tileID;
            previousIndex = thisZoomIndexes.insert(std::move(node)).position;
        }
    }
    // For overscaled tiles the viewport might be showing only a small part of the tile, so the off-screen symbols are
    // left out. Their heights are read again only when the terrain's change.
    const bool overscaled = tileID.overscaleFactor() > 1u;
    const auto view = state ? std::optional(SymbolIndexView::of(*state, elevationKey)) : std::nullopt;
    if (overscaled && previousIndex != thisZoomIndexes.end() &&
        previousIndex->second.bucketInstanceId == bucket.bucketInstanceId && view && bucket.indexedView &&
        bucket.indexedView->closeTo(*view, *state)) {
        return false;
    }
    std::vector<bool> inView;
    if (overscaled) {
        auto& elevations = bucket.anchorElevations;
        if (getElevation && (!elevationKey || bucket.anchorElevationKey != elevationKey ||
                             elevations.size() != bucket.symbolInstances.size())) {
            elevations.assign(bucket.symbolInstances.size(), 0.0f);
            for (std::size_t i = 0; i < elevations.size(); i++) {
                const auto& symbolInstance = bucket.symbolInstances[i];
                if (symbolInstance.check(SYM_GUARD_LOC))
                    elevations[i] = (*getElevation)(symbolInstance.getAnchor().point);
            }
            bucket.anchorElevationKey = elevationKey;
        }
        inView.resize(bucket.symbolInstances.size());
        for (std::size_t i = 0; i < inView.size(); i++) {
            const auto& symbolInstance = bucket.symbolInstances[i];
            inView[i] = symbolInstance.check(SYM_GUARD_LOC) &&
                        isInVewport(projector, symbolInstance.getAnchor().point, getElevation ? elevations[i] : 0.0);
        }
    }

    if (previousIndex != thisZoomIndexes.end()) {
        // The same bucket with the same symbols in view is indexed already: indexing it again gives each the ID it has,
        // at the cost of the whole bucket, on every frame of a pan over overscaled tiles.
        if (previousIndex->second.bucketInstanceId == bucket.bucketInstanceId &&
            (!bucket.hasUninitializedSymbols || inView == bucket.indexedInView)) {
            if (overscaled) bucket.indexedView = view;
            return false;
        } else {
            // We're replacing this bucket with an updated version
            // Remove the old bucket's "used crossTileIDs" now so that the new
            // bucket can claim them. We have to keep the old index entries
            // themselves until the end of 'addBucket' so that we can copy them
            // with 'findMatches'.
            removeBucketCrossTileIDs(tileID.overscaledZ, previousIndex->second);
        }
    }

    bucket.hasUninitializedSymbols = false;

    if (overscaled) {
        for (std::size_t i = 0; i < bucket.symbolInstances.size(); i++) {
            auto& symbolInstance = bucket.symbolInstances[i];
            if (inView[i]) {
                symbolInstance.setCrossTileID(0u);
            } else {
                symbolInstance.setCrossTileID(SymbolInstance::invalidCrossTileID);
                bucket.hasUninitializedSymbols = true;
            }
        }
        bucket.indexedInView = std::move(inView);
        bucket.indexedView = view;
    } else {
        for (auto& symbolInstance : bucket.symbolInstances) {
            symbolInstance.setCrossTileID(0u);
        }
    }

    auto& thisZoomUsedCrossTileIDs = usedCrossTileIDs[tileID.overscaledZ];

    for (auto& it : indexes) {
        auto zoom = it.first;
        const auto& zoomIndexes = it.second;
        if (zoom > tileID.overscaledZ) {
            for (auto& childIndex : zoomIndexes) {
                if (childIndex.second.coord.isChildOf(tileID)) {
                    childIndex.second.findMatches(bucket, tileID, thisZoomUsedCrossTileIDs);
                }
            }
        } else {
            auto parentTileID = tileID.scaledTo(zoom);
            auto parentIndex = zoomIndexes.find(parentTileID);
            if (parentIndex != zoomIndexes.end()) {
                parentIndex->second.findMatches(bucket, tileID, thisZoomUsedCrossTileIDs);
            }
        }
    }

    for (auto& symbolInstance : bucket.symbolInstances) {
        if (symbolInstance.check(SYM_GUARD_LOC) && !symbolInstance.getCrossTileID()) {
            // symbol did not match any known symbol, assign a new id
            symbolInstance.setCrossTileID(++maxCrossTileID);
            thisZoomUsedCrossTileIDs.insert(symbolInstance.getCrossTileID());
        }
    }

    thisZoomIndexes.erase(tileID);
    thisZoomIndexes.emplace(
        std::piecewise_construct,
        std::forward_as_tuple(tileID),
        std::forward_as_tuple(tileID, bucket.symbolInstances, bucket.bucketInstanceId, bucket.bucketLeaderID));
    return true;
}

void CrossTileSymbolLayerIndex::removeBucketCrossTileIDs(uint8_t zoom, const TileLayerIndex& removedBucket) {
    for (const auto& key : removedBucket.indexedSymbolInstances) {
        for (auto indexedSymbolInstance : key.second) {
            usedCrossTileIDs[zoom].erase(indexedSymbolInstance.crossTileID);
        }
    }
}

bool CrossTileSymbolLayerIndex::removeStaleBuckets(const std::unordered_set<uint32_t>& currentIDs) {
    bool tilesChanged = false;
    for (auto& zoomIndexes : indexes) {
        for (auto it = zoomIndexes.second.begin(); it != zoomIndexes.second.end();) {
            if (!currentIDs.contains(it->second.bucketInstanceId)) {
                removeBucketCrossTileIDs(zoomIndexes.first, it->second);
                it = zoomIndexes.second.erase(it);
                tilesChanged = true;
            } else {
                ++it;
            }
        }
    }
    return tilesChanged;
}

CrossTileSymbolIndex::CrossTileSymbolIndex() = default;

auto CrossTileSymbolIndex::addLayer(const RenderLayer& layer,
                                    float lng,
                                    const TransformState& state,
                                    const RenderTerrain* terrain) -> AddLayerResult {
    MLN_TRACE_FUNC();
    MLN_ZONE_STR(layer.getID());

    auto found = layerIndexes.find(layer.getID());
    if (found == layerIndexes.end()) {
        found = layerIndexes
                    .emplace(std::piecewise_construct,
                             std::forward_as_tuple(layer.getID()),
                             std::forward_as_tuple(maxCrossTileID))
                    .first;
    }
    auto& layerIndex = found->second;

    AddLayerResult result = AddLayerResult::NoChanges;
    std::unordered_set<uint32_t> currentBucketIDs;

    layerIndex.handleWrapJump(lng);
    if (terrain && terrain != samplersTerrain) prepare(terrain);
    layerIndex.setView(&state);

    for (const auto& item : layer.getPlacementData()) {
        const RenderTile& renderTile = item.tile;
        Bucket& bucket = item.bucket;
        // Only an overscaled tile's symbols are tested against the viewport, keyed to that tile's own DEM state.
        const std::optional<SymbolElevationFn>* elevation = nullptr;
        if (terrain && renderTile.getOverscaledTileID().overscaleFactor() > 1u) {
            auto [it, inserted] = frameTileElevationKeys.try_emplace(renderTile.id, 0);
            if (inserted) {
                it->second = terrain->elevationKeyForTile(renderTile.id);
            }
            const uint64_t tileKey = it->second;
            layerIndex.setElevationKey(tileKey);
            elevation = &elevationOf(*terrain, renderTile.id, tileKey);
        } else {
            layerIndex.setElevationKey(0);
        }
        auto pair = bucket.registerAtCrossTileIndex(
            layerIndex, renderTile, state, elevation && *elevation ? &**elevation : nullptr);
        assert(pair.first != 0u);
        if (pair.second) result |= AddLayerResult::BucketsAdded;
        currentBucketIDs.insert(pair.first);
    }

    if (layerIndex.removeStaleBuckets(currentBucketIDs)) result |= AddLayerResult::BucketsRemoved;

    return result;
}

void CrossTileSymbolIndex::prepare(const RenderTerrain* terrain) {
    frameTileElevationKeys.clear();
    const uint64_t key = terrain ? terrain->demTilesKey() : 0;
    if (terrain != samplersTerrain || key != samplersKey) {
        samplers.clear();
        samplersTerrain = terrain;
        samplersKey = key;
    }
}

const std::optional<SymbolElevationFn>& CrossTileSymbolIndex::elevationOf(const RenderTerrain& terrain,
                                                                          const UnwrappedTileID& tile,
                                                                          uint64_t tileKey) {
    auto found = samplers.find(tile);
    if (found == samplers.end() || found->second.key != tileKey) {
        found = samplers.insert_or_assign(tile, TileElevation{.key = tileKey, .sampler = terrain.elevationSampler(tile)})
                    .first;
    }
    return found->second.sampler;
}

void CrossTileSymbolIndex::pruneUnusedLayers(const std::set<std::string>& usedLayers) {
    MLN_TRACE_FUNC();

    for (auto it = layerIndexes.begin(); it != layerIndexes.end();) {
        if (!usedLayers.contains(it->first)) {
            it = layerIndexes.erase(it);
        } else {
            ++it;
        }
    }
}

void CrossTileSymbolIndex::reset() {
    layerIndexes.clear();
}

} // namespace mln
