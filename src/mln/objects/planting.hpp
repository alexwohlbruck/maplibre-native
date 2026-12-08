#pragma once

#include <mln/objects/gather.hpp>
#include <mln/objects/object_instance.hpp>

#include <functional>
#include <algorithm>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace mln {
namespace objects {

/// The web's `planting.ts`: areas planted on a jittered grid anchored to the world, kept off the ways, buildings,
/// water and open ground.

/// One mercator metre: a metre of ground at the equator.
inline constexpr double mercatorMetre = 1 / 40075016.686;

/// Items bucketed by cell, each cell's in the order they were added: a sorted key list over one array, so building it
/// makes a few allocations rather than one per cell.
template <typename T>
struct CellIndex {
    std::vector<uint64_t> keys;
    std::vector<uint32_t> starts;
    std::vector<const T*> items;

    std::span<const T* const> find(uint64_t key) const {
        const auto it = std::ranges::lower_bound(keys, key);
        if (it == keys.end() || *it != key) return {};
        const auto k = static_cast<std::size_t>(it - keys.begin());
        return {items.data() + starts[k], items.data() + starts[k + 1]};
    }
};

/// Polygons objects may not stand in and way segments with their clearance, in mercator units, bucketed by cell.
struct Exclusions {
    CellIndex<std::vector<Ring>> areas;
    /// `[x0, y0, x1, y1, clearance]`
    CellIndex<std::array<double, 5>> segments;
    double cell = 0;
    /// What the buckets point into: the areas' polygons, read once per feature, and the way segments.
    std::vector<std::shared_ptr<const std::vector<std::vector<Ring>>>> polygons;
    std::vector<std::array<double, 5>> ways;

    Exclusions() = default;
    Exclusions(Exclusions&&) = default;
    Exclusions& operator=(Exclusions&&) = default;
    Exclusions(const Exclusions&) = delete;
    Exclusions& operator=(const Exclusions&) = delete;
};

/// Index the ways and areas to keep clear of (the web's `buildExclusions`).
Exclusions buildExclusions(const std::vector<SourceFeature>& ways, const std::vector<const SourceFeature*>& areas);

/// Even-odd inside spans of a horizontal line through a polygon's rings.
std::vector<std::array<double, 2>> spansAt(const std::vector<Ring>& rings, double y);
/// Where the line at `y` between `x0` and `x1` is blocked, each widened by `pad`; sorted, may overlap.
std::vector<std::array<double, 2>> blockedAlong(const Exclusions&, double y, double x0, double x1, double pad);

struct Grid {
    double dx, dy, jitter;
};

/// A planted grid point: lng, lat, cell, and whether every cell near it is planted too.
struct PlantedPoint {
    double lng, lat;
    int32_t i, j;
    bool interior;
};

std::vector<PlantedPoint> plant(
    const std::vector<Ring>& rings, const Bounds& bounds, const Exclusions*, const Grid&, int stride = 1);

double screenSpacing(const PlantingCamera&, double dx, double dy, double cell);
double falloff(double apart, double spacing, double floor = 0);
int latticeLevel(int32_t i, int32_t j);
bool keeps(int32_t i, int32_t j, double level, double floor = 0);
double plantingLevel(const PlantingCamera&, Point center, double reach, double cell, double x, double y, double floor = 0);

/// Where a planted object stands in its area and how thinly it is planted there.
struct PlantedPlace {
    bool interior = false;
    bool sparse = false;
    double level = 0;
};

/// The web's `plantedSpec`: an area spec planted with a falloff or within a budget around the centre.
struct PlantedSpec {
    ObjectSource source;
    std::string sourceLayer;
    float minzoom;
    std::optional<std::size_t> budget;
    std::optional<double> falloffFull;
    std::optional<double> sparseBelow;
    std::function<std::optional<Grid>(const SourceFeature&)> grid;
    std::function<bool(const SourceFeature&)> clear;
    std::function<std::optional<ObjectInstance>(
        const SourceFeature&, double lng, double lat, int32_t i, int32_t j, const PlantedPlace&)>
        instance;
};

/// What a planted spec keeps from one gather to the next: the cells shown, so a small pan never drops a visible one.
struct PlantingMemory {
    std::unordered_set<int64_t> wasShown;
    std::unordered_set<int64_t> nowShown;
};

/// The exclusions a planting reads, built when first wanted.
struct ExclusionSource {
    std::function<const Exclusions&()> open;
    std::function<const Exclusions&()> built;
};

/// Every object a planted spec places in one gather.
void runPlanted(const PlantedSpec&, const Gather&, PlantingMemory&, ExclusionSource&, std::vector<ObjectInstance>& out);

/// The kinds, exported for their tests.
ObjectInstance forestTree(double lng,
                          double lat,
                          int32_t i,
                          int32_t j,
                          const PlantedPlace&,
                          const std::optional<std::string>& genus,
                          const std::optional<std::string>& leafType,
                          const std::function<bool(const std::string&)>& hasModel);
std::optional<ObjectInstance> areaObject(
    const std::string& kind, double lng, double lat, int32_t i, int32_t j, const std::optional<std::string>& shape);

struct SolarRow {
    double lng, lat, length;
};
std::vector<SolarRow> solarRows(const std::vector<std::vector<Ring>>& polygons,
                                const Bounds& bounds,
                                const Exclusions*);
ObjectInstance solarRow(const SolarRow&);

} // namespace objects
} // namespace mln
