#pragma once

#include <mln/terrain/carving.hpp>

#include <functional>
#include <string>
#include <utility>

namespace mln {

class DEMData;

namespace terrain {

/// Every owner's carvings at one moment, in the order they are carved: immutable, shared with the DEM workers
class CarvingSet {
public:
    struct Entry {
        std::string owner;
        std::string key;
        CarvingPtr carving;
        /// Whether its owner asked for finer terrain under it
        bool focus;
    };

    CarvingSet(std::vector<Entry>, std::vector<Bounds> focusAreas, uint64_t revision);

    const std::vector<Entry>& getEntries() const { return entries; }
    /// Where finer terrain is served: under the carvings of the owners that asked for it
    const std::vector<Bounds>& getFocusAreas() const { return focusAreas; }
    /// Bumped with every new set
    uint64_t getRevision() const { return revision; }
    bool empty() const { return entries.empty(); }

    /// Whether a fine DEM tile there is built, rather than left to its parent
    bool focuses(const CanonicalTileID&) const;

    /// Carve every carving that reaches the tile into it, in order; whether anything changed
    bool carve(Elevation&, const CanonicalTileID&) const;
    bool carve(DEMData&, const CanonicalTileID&) const;

    /// The areas whose ground differs between `previous` and this set: under each carving that came, went, or
    /// gained or lost its focus. Null `previous` is an empty set.
    std::vector<Bounds> changedSince(const CarvingSet* previous) const;

private:
    std::vector<Entry> entries;
    std::vector<Bounds> focusAreas;
    uint64_t revision;
};

using CarvingSetPtr = std::shared_ptr<const CarvingSet>;

/// Shapes carved into the terrain's DEM tiles as they are parsed. Each owner's carvings are kept apart and carved in
/// rank order; every change makes a new immutable CarvingSet, which the DEM source hands its tiles, parsing again
/// from their bytes those the change reaches. Owned by the renderer and used on its thread.
class TerrainCarver {
public:
    /// One owner's carvings, by key, in the order they are carved
    using Carvings = std::vector<std::pair<std::string, CarvingPtr>>;

    struct Options {
        /// Owners are carved lowest rank first, so a cut lands in ground already filled
        int rank = 0;
        /// Serve finer terrain (the DEM source's fine zooms) under this owner's carvings
        bool focus = false;
        /// Each carving only ever grows over the one it replaces. Kept for parity with the web; the ground a
        /// replaced carving spanned is parsed again either way, so it changes nothing here.
        bool widens = false;
    };

    TerrainCarver();

    /// Take on an owner's new set; nothing changes when it has the same keys as the last. An empty set clears it.
    void set(const std::string& owner, Carvings, Options);
    /// Let go of an owner's carvings, giving back the ground they changed
    void clear(const std::string& owner);

    /// How many carvings there are across all owners
    size_t size() const { return current->getEntries().size(); }
    const CarvingSetPtr& getCarvings() const { return current; }

    /// Called whenever the carvings change, to have a frame drawn
    void setChangeCallback(std::function<void()> callback) { onChange = std::move(callback); }

private:
    struct Owned {
        std::string owner;
        Carvings carvings;
        Options options;
    };

    void publish();

    /// In the order owners first set carvings, which orders equal ranks
    std::vector<Owned> owners;
    CarvingSetPtr current;
    std::function<void()> onChange;
};

} // namespace terrain
} // namespace mln
