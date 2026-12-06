#pragma once

#include <mln/terrain/carving.hpp>
#include <mln/terrain/heights.hpp>

#include <functional>
#include <list>
#include <memory>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <variant>

namespace mln {

class FileSource;
class Scheduler;

namespace terrain {

/// One tile's heights as loaded: none where the source has no tile there; `failed` to be asked again later
struct LoadedHeights {
    std::optional<Heights> heights;
    bool failed = false;
};

/// Loads one tile's heights, calling back on the calling thread
using HeightsLoader = std::function<void(const CanonicalTileID&, std::function<void(LoadedHeights)>)>;

/// A loader reading a raster-dem tileset's tiles through a FileSource, decoding them off the calling thread
HeightsLoader fileSourceHeights(std::shared_ptr<FileSource>, const Tileset&);

/// The ground read from a DEM's tiles at one fixed zoom, uncarved. The drawn terrain varies with the camera (a
/// pitched view loads coarser tiles farther away); one zoom gives a point the same height however the map looks
/// at it. Heights are true metres, before exaggeration. Used on one thread.
class GroundSampler {
public:
    struct Options {
        /// The zoom read everywhere; where the source has no tile there, its parents are tried down to `minZoom`
        uint8_t zoom;
        uint8_t minZoom = 0;
        /// Tiles kept, past those being read
        size_t capacity = 16;
        /// Runs as each tile arrives
        std::function<void()> onLoad = {};
    };

    GroundSampler(HeightsLoader, Options);
    ~GroundSampler();

    /// Height at a mercator point: nullopt while its tile loads, NaN where the source has none
    std::optional<double> at(const Point&);

private:
    struct Missing {};
    struct Loading {};
    using Entry = std::variant<Heights, Missing, Loading>;

    const Entry& entry(const CanonicalTileID&);
    void settle(const CanonicalTileID&, Entry);
    void forget(const CanonicalTileID&);

    HeightsLoader load;
    Options options;
    /// Most recently used last, so the first is evicted first
    std::list<std::pair<CanonicalTileID, Entry>> tiles;
    std::unordered_map<CanonicalTileID, decltype(tiles)::iterator> index;
    /// Tiles read in this run-loop pass and the last: a caller's whole pass, which eviction leaves be. Evicting part
    /// of a pass larger than the capacity has the next pass ask for it again.
    std::unordered_set<CanonicalTileID> reading;
    std::unordered_set<CanonicalTileID> read;
    bool rollScheduled = false;
    /// Lets the loads and the pass roll that outlive the sampler know it is gone
    std::shared_ptr<GroundSampler*> self;
};

} // namespace terrain
} // namespace mln
