#pragma once

#include <mln/layout/symbol_height.hpp>
#include <mln/tile/tile_id.hpp>
#include <mln/util/bitmask_operations.hpp>
#include <mln/util/constants.hpp>
#include <mln/util/containers.hpp>
#include <mln/util/geometry.hpp>
#include <mln/util/mat4.hpp>

#include <functional>
#include <map>
#include <set>
#include <vector>
#include <string>
#include <memory>
#include <thread>
#include <unordered_map>
#include <unordered_set>

namespace mln {

class SymbolInstance;
class RenderLayer;
class RenderTerrain;
class SymbolBucket;
class TileProjector;
class TransformState;

class IndexedSymbolInstance {
public:
    IndexedSymbolInstance(uint32_t crossTileID_, Point<int64_t> coord_)
        : crossTileID(crossTileID_),
          coord(coord_) {}

    uint32_t crossTileID;
    Point<int64_t> coord;
};

class TileLayerIndex {
public:
    TileLayerIndex(OverscaledTileID coord,
                   std::vector<SymbolInstance>&,
                   uint32_t bucketInstanceId,
                   std::string bucketLeaderId);

    Point<int64_t> getScaledCoordinates(const SymbolInstance&, const OverscaledTileID&) const;
    void findMatches(SymbolBucket&, const OverscaledTileID&, mln::unordered_set<uint32_t>&) const;

    OverscaledTileID coord;
    uint32_t bucketInstanceId;
    std::string bucketLeaderId;
    mln::unordered_map<std::u16string, std::vector<IndexedSymbolInstance>> indexedSymbolInstances;
};

/// The view an overscaled bucket's symbols were tested against. The test keeps a whole viewport of margin on every
/// side, so a view a quarter of the viewport away, at about the same zoom, angle and terrain, needs no new test.
struct SymbolIndexView {
    double x = 0, y = 0;
    double zoom = 0, bearing = 0, pitch = 0;
    uint64_t elevation = 0;

    static SymbolIndexView of(const TransformState&, uint64_t elevationKey);
    bool closeTo(const SymbolIndexView&, const TransformState&) const;
};

class CrossTileSymbolLayerIndex {
public:
    CrossTileSymbolLayerIndex(uint32_t& maxCrossTileID);
    /// `getElevation` lifts the anchors onto the terrain for the viewport test of an overscaled
    /// tile; null tests them at sea level.
    bool addBucket(const OverscaledTileID&,
                   const TileProjector&,
                   SymbolBucket&,
                   const SymbolElevationFn* getElevation = nullptr);
    bool removeStaleBuckets(const std::unordered_set<uint32_t>& currentIDs);
    void handleWrapJump(float newLng);
    /// The terrain state the elevations `addBucket` reads come from; 0 reads them afresh every time.
    void setElevationKey(uint64_t key) { elevationKey = key; }
    /// The view `addBucket` tests overscaled buckets in; unset tests them every time.
    void setView(const TransformState* state_) { state = state_; }

private:
    void removeBucketCrossTileIDs(uint8_t zoom, const TileLayerIndex& removedBucket);

    std::map<uint8_t, std::map<OverscaledTileID, TileLayerIndex>> indexes;
    std::map<uint8_t, mln::unordered_set<uint32_t>> usedCrossTileIDs;
    float lng = 0;
    uint64_t elevationKey = 0;
    const TransformState* state = nullptr;
    uint32_t& maxCrossTileID;
};

class CrossTileSymbolIndex {
public:
    CrossTileSymbolIndex();

    enum class AddLayerResult : uint8_t {
        NoChanges = 0,
        BucketsAdded = 1 << 0,
        BucketsRemoved = 1 << 1
    };

    /// Reads the terrain's state once for the layers added next (addLayer): call before adding them.
    void prepare(const RenderTerrain* terrain);

    /// With terrain, the symbols of overscaled tiles are tested against the viewport at the
    /// terrain's height under them.
    AddLayerResult addLayer(const RenderLayer& layer,
                            float lng,
                            const TransformState&,
                            const RenderTerrain* terrain = nullptr);
    void pruneUnusedLayers(const std::set<std::string>&);

    void reset();

    const std::thread::id renderThreadID = std::this_thread::get_id();

private:
    struct TileElevation {
        uint64_t key = 0;
        std::optional<SymbolElevationFn> sampler;
    };
    /// The terrain's height sampler for a tile, kept while that tile's DEM state stays the same
    const std::optional<SymbolElevationFn>& elevationOf(const RenderTerrain&, const UnwrappedTileID&, uint64_t tileKey);

    std::map<std::string, CrossTileSymbolLayerIndex> layerIndexes;
    uint32_t maxCrossTileID = 0;
    const RenderTerrain* samplersTerrain = nullptr;
    uint64_t samplersKey = 0;
    mln::unordered_map<UnwrappedTileID, TileElevation> samplers;
    mln::unordered_map<UnwrappedTileID, uint64_t> frameTileElevationKeys;
};

} // namespace mln
