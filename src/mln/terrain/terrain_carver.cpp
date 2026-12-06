#include <mln/terrain/terrain_carver.hpp>

#include <mln/geometry/dem_data.hpp>

#include <algorithm>
#include <set>

namespace mln {
namespace terrain {

namespace {

/// A DEM tile's pixels, read and written in metres through its own encoding
class DEMElevation final : public Elevation {
public:
    explicit DEMElevation(DEMData& dem_)
        : dem(dem_) {}

    int32_t dim() const override { return dem.dim; }
    int32_t border() const override { return 2; }
    double get(int32_t x, int32_t y) const override { return dem.getElevation(x, y); }
    void set(int32_t x, int32_t y, double metres) override { dem.set(x, y, metres); }

private:
    DEMData& dem;
};

std::vector<Bounds> boundsOutside(const CarvingSet& from, const CarvingSet* other) {
    // A focused carving is told apart from the same one unfocused: its fine tiles are built or left empty
    const auto identity = [](const CarvingSet::Entry& entry) {
        return std::pair<const Carving*, bool>(entry.carving.get(), entry.focus);
    };
    std::set<std::pair<const Carving*, bool>> kept;
    if (other) {
        for (const auto& entry : other->getEntries()) kept.insert(identity(entry));
    }
    std::vector<Bounds> out;
    for (const auto& entry : from.getEntries()) {
        if (!kept.contains(identity(entry))) out.push_back(entry.carving->bounds);
    }
    return out;
}

} // namespace

CarvingSet::CarvingSet(std::vector<Entry> entries_, std::vector<Bounds> focusAreas_, uint64_t revision_)
    : entries(std::move(entries_)),
      focusAreas(std::move(focusAreas_)),
      revision(revision_) {}

bool CarvingSet::focuses(const CanonicalTileID& id) const {
    return tileUnder(id, focusAreas);
}

bool CarvingSet::carve(Elevation& tile, const CanonicalTileID& id) const {
    bool carved = false;
    const Bounds area = tileBounds(id);
    for (const auto& entry : entries) {
        if (area.meets(entry.carving->bounds) && entry.carving->carve(tile, id)) carved = true;
    }
    return carved;
}

bool CarvingSet::carve(DEMData& dem, const CanonicalTileID& id) const {
    DEMElevation tile(dem);
    return carve(tile, id);
}

std::vector<Bounds> CarvingSet::changedSince(const CarvingSet* previous) const {
    auto changed = boundsOutside(*this, previous);
    if (previous) {
        auto gone = boundsOutside(*previous, this);
        changed.insert(changed.end(), gone.begin(), gone.end());
    }
    return changed;
}

TerrainCarver::TerrainCarver()
    : current(std::make_shared<const CarvingSet>(std::vector<CarvingSet::Entry>{}, std::vector<Bounds>{}, 0)) {}

void TerrainCarver::set(const std::string& owner, Carvings next, Options options) {
    const auto found = std::ranges::find(owners, owner, &Owned::owner);
    const Carvings none;
    const Carvings& had = found != owners.end() ? found->carvings : none;
    const auto sameKeys = next.size() == had.size() && std::ranges::all_of(next, [&](const auto& entry) {
                              return std::ranges::find(had, entry.first, &Carvings::value_type::first) != had.end();
                          });
    if (sameKeys) {
        return;
    }
    if (next.empty()) {
        owners.erase(found);
    } else if (found != owners.end()) {
        found->carvings = std::move(next);
        found->options = options;
    } else {
        owners.push_back({.owner = owner, .carvings = std::move(next), .options = options});
    }
    publish();
}

void TerrainCarver::clear(const std::string& owner) {
    set(owner, {}, {});
}

void TerrainCarver::publish() {
    std::vector<const Owned*> ranked;
    ranked.reserve(owners.size());
    for (const auto& owned : owners) ranked.push_back(&owned);
    std::ranges::stable_sort(ranked, {}, [](const Owned* owned) { return owned->options.rank; });

    std::vector<CarvingSet::Entry> entries;
    std::vector<Bounds> focusAreas;
    for (const Owned* owned : ranked) {
        for (const auto& [key, carving] : owned->carvings) {
            entries.push_back({.owner = owned->owner, .key = key, .carving = carving, .focus = owned->options.focus});
            if (owned->options.focus) focusAreas.push_back(carving->bounds);
        }
    }
    current = std::make_shared<const CarvingSet>(std::move(entries), std::move(focusAreas), current->getRevision() + 1);
    if (onChange) onChange();
}

} // namespace terrain
} // namespace mln
