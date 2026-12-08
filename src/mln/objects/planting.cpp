#include <mln/objects/planting.hpp>

#include <mln/objects/object_specs.hpp>
#include <mln/objects/vary.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <unordered_map>

namespace mln {
namespace objects {

namespace {

constexpr double pi = std::numbers::pi;
constexpr double inf = std::numeric_limits<double>::infinity();

double clearanceOf(const std::optional<std::string>& cls) {
    static const std::unordered_map<std::string, double> clearance{
        {"motorway", 16},
        {"trunk", 13},
        {"primary", 12},
        {"secondary", 10},
        {"tertiary", 9},
        {"minor", 7},
        {"service", 6},
        {"track", 4},
        {"path", 3},
        {"rail", 6},
        {"transit", 6},
    };
    if (cls) {
        if (const auto it = clearance.find(*cls); it != clearance.end()) return it->second;
    }
    return 5;
}

uint64_t cellKey(int64_t i, int64_t j) {
    return (static_cast<uint64_t>(static_cast<uint32_t>(i)) << 32) | static_cast<uint32_t>(j);
}

bool within(const std::vector<std::array<double, 2>>& spans, double x) {
    return std::ranges::any_of(spans, [&](const auto& s) { return x >= s[0] && x < s[1]; });
}

bool inside(const std::vector<Ring>& rings, double x, double y) {
    bool hit = false;
    for (const auto& ring : rings) {
        for (std::size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
            const double x0 = ring[j][0], y0 = ring[j][1], x1 = ring[i][0], y1 = ring[i][1];
            if ((y0 > y) != (y1 > y) && x < x0 + ((y - y0) / (y1 - y0)) * (x1 - x0)) hit = !hit;
        }
    }
    return hit;
}

double segmentDistanceSquared(double px, double py, const std::array<double, 5>& s) {
    const double dx = s[2] - s[0], dy = s[3] - s[1];
    const double length = dx * dx + dy * dy;
    const double t = std::max(0.0, std::min(1.0, ((px - s[0]) * dx + (py - s[1]) * dy) / (length != 0 ? length : 1)));
    const double ex = s[0] + t * dx - px, ey = s[1] + t * dy - py;
    return ex * ex + ey * ey;
}

bool nearWay(const Exclusions& ex, double x, double y) {
    const auto ci = static_cast<int64_t>(std::floor(x / ex.cell));
    const auto cj = static_cast<int64_t>(std::floor(y / ex.cell));
    for (int di = -1; di <= 1; di++) {
        for (int dj = -1; dj <= 1; dj++) {
            for (const auto* s : ex.segments.find(cellKey(ci + di, cj + dj))) {
                if (segmentDistanceSquared(x, y, *s) < (*s)[4] * (*s)[4]) return true;
            }
        }
    }
    return false;
}

bool inArea(const Exclusions& ex, double x, double y) {
    const auto cell = cellKey(static_cast<int64_t>(std::floor(x / ex.cell)),
                              static_cast<int64_t>(std::floor(y / ex.cell)));
    return std::ranges::any_of(ex.areas.find(cell), [&](const auto* rings) { return inside(*rings, x, y); });
}

bool excluded(const Exclusions* ex, double x, double y) {
    return ex && (nearWay(*ex, x, y) || inArea(*ex, x, y));
}

std::optional<std::array<double, 2>> wayCrossing(const std::array<double, 5>& s, double y, double pad) {
    const double x0 = s[0], y0 = s[1], x1 = s[2], y1 = s[3];
    const double r = s[4] + pad;
    double lo = inf, hi = -inf;
    for (const auto& [cx, cy] : {std::array<double, 2>{x0, y0}, std::array<double, 2>{x1, y1}}) {
        const double h = r * r - (y - cy) * (y - cy);
        if (h < 0) continue;
        lo = std::min(lo, cx - std::sqrt(h));
        hi = std::max(hi, cx + std::sqrt(h));
    }
    const double dx = x1 - x0, dy = y1 - y0;
    const double length = std::hypot(dx, dy);
    if (length > 0 && dy != 0) {
        const std::array<std::array<double, 4>, 2> rows{{{dx, (y - y0) * dy, 0, length * length},
                                                         {dy, -(y - y0) * dx, -r * length, r * length}}};
        std::array<std::array<double, 2>, 2> bounds{};
        for (int k = 0; k < 2; k++) {
            const auto [kk, c, min, max] = rows[k];
            const double a = (min - c) / kk + x0, b = (max - c) / kk + x0;
            if (kk > 0) bounds[k] = {a, b};
            else if (kk < 0) bounds[k] = {b, a};
            else bounds[k] = c >= min && c <= max ? std::array<double, 2>{-inf, inf} : std::array<double, 2>{inf, -inf};
        }
        const double a = std::max(bounds[0][0], bounds[1][0]), b = std::min(bounds[0][1], bounds[1][1]);
        if (a <= b) {
            lo = std::min(lo, a);
            hi = std::max(hi, b);
        }
    }
    if (lo <= hi) return std::array<double, 2>{lo, hi};
    return std::nullopt;
}

Bounds intersect(const Bounds& a, const Bounds& b) {
    return {std::max(a.minX, b.minX), std::max(a.minY, b.minY), std::min(a.maxX, b.maxX), std::min(a.maxY, b.maxY)};
}

Bounds extentOf(const std::vector<std::vector<Ring>>& polygons) {
    Bounds out{inf, inf, -inf, -inf};
    for (const auto& polygon : polygons) {
        if (polygon.empty()) continue;
        for (const auto& [x, y] : polygon[0]) {
            out = {std::min(out.minX, x), std::min(out.minY, y), std::max(out.maxX, x), std::max(out.maxY, y)};
        }
    }
    return out;
}

constexpr int interiorReach = 2;
constexpr double dither = 0.7;
constexpr int blockCells = 16;
constexpr double hysteresis = 0.5;

} // namespace

std::vector<std::array<double, 2>> spansAt(const std::vector<Ring>& rings, double y) {
    std::vector<double> xs;
    for (const auto& ring : rings) {
        for (std::size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
            const double x0 = ring[j][0], y0 = ring[j][1], x1 = ring[i][0], y1 = ring[i][1];
            if ((y0 > y) != (y1 > y)) xs.push_back(x0 + ((y - y0) / (y1 - y0)) * (x1 - x0));
        }
    }
    std::ranges::sort(xs);
    std::vector<std::array<double, 2>> spans;
    for (std::size_t i = 0; i + 1 < xs.size(); i += 2) spans.push_back({xs[i], xs[i + 1]});
    return spans;
}

std::vector<std::array<double, 2>> blockedAlong(const Exclusions& ex, double y, double x0, double x1, double pad) {
    std::vector<std::array<double, 2>> blocked;
    std::vector<const void*> seen;
    const auto firstSight = [&](const void* item) {
        const auto at = std::ranges::lower_bound(seen, item);
        if (at != seen.end() && *at == item) return false;
        seen.insert(at, item);
        return true;
    };
    const auto j = static_cast<int64_t>(std::floor(y / ex.cell));
    for (auto i = static_cast<int64_t>(std::floor(x0 / ex.cell)) - 1; i <= static_cast<int64_t>(std::floor(x1 / ex.cell)) + 1;
         i++) {
        for (int dj = -1; dj <= 1; dj++) {
            for (const auto* s : ex.segments.find(cellKey(i, j + dj))) {
                if (!firstSight(s)) continue;
                if (const auto span = wayCrossing(*s, y, pad)) blocked.push_back(*span);
            }
            for (const auto* rings : ex.areas.find(cellKey(i, j + dj))) {
                if (!firstSight(rings)) continue;
                for (const auto& [a, b] : spansAt(*rings, y)) blocked.push_back({a - pad, b + pad});
            }
        }
    }
    std::ranges::stable_sort(blocked, [](const auto& a, const auto& b) { return a[0] < b[0]; });
    return blocked;
}

Exclusions buildExclusions(const std::vector<SourceFeature>& ways, const std::vector<const SourceFeature*>& areas) {
    Exclusions ex;
    const double metre = mercatorMetre;
    ex.cell = 32 * metre;
    const double cell = ex.cell;
    // Each item's cells, as (cell, item) in the order added; bucketed once every item is held
    std::vector<std::pair<uint64_t, uint32_t>> segmentCells, areaCells;
    for (const auto& way : ways) {
        const auto brunnel = way.string("brunnel");
        if (brunnel == "tunnel" || brunnel == "bridge") continue;
        if (way.type() != FeatureType::LineString) continue;
        const double clearance = clearanceOf(way.string("class")) * metre;
        for (const auto& line : way.lines()) {
            for (std::size_t k = 1; k < line.size(); k++) {
                const std::array<double, 5> v{
                    mercX(line[k - 1][0]), mercY(line[k - 1][1]), mercX(line[k][0]), mercY(line[k][1]), clearance};
                const auto i0 = static_cast<int64_t>(std::floor((std::min(v[0], v[2]) - clearance) / cell));
                const auto i1 = static_cast<int64_t>(std::floor((std::max(v[0], v[2]) + clearance) / cell));
                const auto j0 = static_cast<int64_t>(std::floor((std::min(v[1], v[3]) - clearance) / cell));
                const auto j1 = static_cast<int64_t>(std::floor((std::max(v[1], v[3]) + clearance) / cell));
                if ((i1 - i0) * (j1 - j0) > 400) continue;
                const auto index = static_cast<uint32_t>(ex.ways.size());
                for (auto i = i0; i <= i1; i++) {
                    for (auto j = j0; j <= j1; j++) segmentCells.emplace_back(cellKey(i, j), index);
                }
                ex.ways.push_back(v);
            }
        }
    }
    std::vector<const std::vector<Ring>*> areaRings;
    for (const auto* area : areas) {
        area->polygons();
        ex.polygons.push_back(area->polygonsRead);
        for (const auto& rings : *area->polygonsRead) {
            if (rings.empty()) continue;
            double minX = inf, minY = inf, maxX = -inf, maxY = -inf;
            for (const auto& [x, y] : rings[0]) {
                minX = std::min(minX, x);
                maxX = std::max(maxX, x);
                minY = std::min(minY, y);
                maxY = std::max(maxY, y);
            }
            const auto i0 = static_cast<int64_t>(std::floor(minX / cell)), i1 = static_cast<int64_t>(std::floor(maxX / cell));
            const auto j0 = static_cast<int64_t>(std::floor(minY / cell)), j1 = static_cast<int64_t>(std::floor(maxY / cell));
            if ((i1 - i0) * (j1 - j0) > 2500) continue;
            const auto index = static_cast<uint32_t>(areaRings.size());
            for (auto i = i0; i <= i1; i++) {
                for (auto j = j0; j <= j1; j++) areaCells.emplace_back(cellKey(i, j), index);
            }
            areaRings.push_back(&rings);
        }
    }
    const auto bucket = [](auto& index, auto& cells, const auto& itemAt) {
        std::ranges::stable_sort(cells, {}, &std::pair<uint64_t, uint32_t>::first);
        index.items.reserve(cells.size());
        for (const auto& [key, item] : cells) {
            if (index.keys.empty() || index.keys.back() != key) {
                index.keys.push_back(key);
                index.starts.push_back(static_cast<uint32_t>(index.items.size()));
            }
            index.items.push_back(itemAt(item));
        }
        index.starts.push_back(static_cast<uint32_t>(index.items.size()));
    };
    bucket(ex.segments, segmentCells, [&](uint32_t item) { return &ex.ways[item]; });
    bucket(ex.areas, areaCells, [&](uint32_t item) { return areaRings[item]; });
    return ex;
}

std::vector<PlantedPoint> plant(
    const std::vector<Ring>& rings, const Bounds& bounds, const Exclusions* ex, const Grid& grid, int stride) {
    const double sx = grid.dx * mercatorMetre, sy = grid.dy * mercatorMetre;
    const double slack = (1 - grid.jitter) / 2;
    double minX = inf, minY = inf, maxX = -inf, maxY = -inf;
    if (!rings.empty()) {
        for (const auto& [x, y] : rings[0]) {
            minX = std::min(minX, x);
            maxX = std::max(maxX, x);
            minY = std::min(minY, y);
            maxY = std::max(maxY, y);
        }
    }
    const auto j0 = static_cast<int32_t>(std::floor(std::max(minY, bounds.minY) / sy));
    const auto j1 = static_cast<int32_t>(std::floor(std::min(maxY, bounds.maxY) / sy));
    const auto i0 = static_cast<int32_t>(std::floor(std::max(minX, bounds.minX) / sx));
    const auto i1 = static_cast<int32_t>(std::floor(std::min(maxX, bounds.maxX) / sx));
    if (i1 < i0 || j1 < j0) return {};

    const auto point = [&](int32_t i, int32_t j) -> Point {
        return {(i + slack + cellHash(i, j, 1) * grid.jitter) * sx, (j + slack + cellHash(i, j, 2) * grid.jitter) * sy};
    };
    const auto inBounds = [&](double x, double y) {
        return !(x < bounds.minX || x >= bounds.maxX || y < bounds.minY || y >= bounds.maxY);
    };

    std::vector<PlantedPoint> out;
    if (stride > 1) {
        const auto first = [&](int32_t n) {
            return static_cast<int32_t>(std::ceil(static_cast<double>(n) / stride) * stride);
        };
        for (int32_t j = first(j0); j <= j1; j += stride) {
            const auto spans = spansAt(rings, (j + 0.5) * sy);
            if (spans.empty()) continue;
            for (int32_t i = first(i0); i <= i1; i += stride) {
                const auto [x, y] = point(i, j);
                if (!inBounds(x, y)) continue;
                if (within(spans, x) && !excluded(ex, x, y)) out.push_back({lngOf(x), latOf(y), i, j, false});
            }
        }
        return out;
    }

    const int r = interiorReach;
    const int32_t width = i1 - i0 + 1 + 2 * r;
    std::vector<uint8_t> clear(static_cast<std::size_t>(width) * (j1 - j0 + 1 + 2 * r));
    const auto at = [&](int32_t i, int32_t j) {
        return static_cast<std::size_t>(j - j0 + r) * width + (i - i0 + r);
    };
    for (int32_t j = j0 - r; j <= j1 + r; j++) {
        const auto spans = spansAt(rings, (j + 0.5) * sy);
        if (spans.empty()) continue;
        for (int32_t i = i0 - r; i <= i1 + r; i++) {
            const auto [x, y] = point(i, j);
            if (within(spans, x) && !excluded(ex, x, y)) clear[at(i, j)] = 1;
        }
    }
    for (int32_t j = j0; j <= j1; j++) {
        for (int32_t i = i0; i <= i1; i++) {
            if (!clear[at(i, j)]) continue;
            const auto [x, y] = point(i, j);
            if (!inBounds(x, y)) continue;
            bool interior = true;
            for (int dj = -r; dj <= r && interior; dj++) {
                for (int di = -r; di <= r; di++) {
                    if (!clear[at(i + di, j + dj)]) {
                        interior = false;
                        break;
                    }
                }
            }
            out.push_back({lngOf(x), latOf(y), i, j, interior});
        }
    }
    return out;
}

double screenSpacing(const PlantingCamera& camera, double dx, double dy, double cell) {
    const double distance = std::hypot(dx, dy, camera.altitude);
    return ((camera.focal * cell) / distance) * std::sqrt(std::max(camera.altitude / distance, 0.05));
}

double falloff(double apart, double spacing, double floor) {
    return std::max(floor, 1 + std::log2(spacing / std::max(apart, 1e-12)));
}

int latticeLevel(int32_t i, int32_t j) {
    int level = 0;
    while (level < 16 && ((i | j) & ((1 << (level + 1)) - 1)) == 0) level++;
    return level;
}

bool keeps(int32_t i, int32_t j, double level, double floor) {
    return latticeLevel(i, j) >= std::max(floor, std::floor(level + (cellHash(i, j, 10) - 0.5) * dither));
}

double plantingLevel(
    const PlantingCamera& camera, Point center, double reach, double cell, double x, double y, double floor) {
    const double onScreen = falloff(screenSpacing(camera, x - camera.x, y - camera.y, cell), camera.spacing);
    const double near = 2 * std::log2(std::max(std::hypot(x - center[0], y - center[1]), 1e-12) / reach);
    return std::max(floor, std::min(onScreen, near));
}

void runPlanted(
    const PlantedSpec& spec, const Gather& gather, PlantingMemory& memory, ExclusionSource& exclusions, std::vector<ObjectInstance>& out) {
    const auto& view = gather.view;
    if (view.zoom < spec.minzoom) return;

    if (memory.nowShown.size() >= memory.wasShown.size() / 2) memory.wasShown = std::move(memory.nowShown);
    memory.nowShown = {};
    const double floor = spec.sparseBelow && view.zoom < *spec.sparseBelow ? 1 : 0;
    std::optional<Bounds> viewBounds;
    std::optional<std::array<double, 4>> inView;
    if (view.bounds) {
        const auto [w, s, e, n] = *view.bounds;
        const double x0 = mercX(w), x1 = mercX(e), y0 = mercY(n), y1 = mercY(s);
        const double pad = std::max(x1 - x0, y1 - y0) * 0.35;
        viewBounds = Bounds{x0 - pad, y0 - pad, x1 + pad, y1 + pad};
        const double degrees = std::max(e - w, n - s) * 0.35;
        inView = std::array<double, 4>{w - degrees, s - degrees, e + degrees, n + degrees};
    }
    const Point center{mercX(view.center[0]), mercY(view.center[1])};
    const auto& camera = view.camera;

    const auto cellOf = [](const Grid& grid) {
        return std::max(grid.dx, grid.dy) * mercatorMetre;
    };
    const auto levelAt = [&](const Grid& grid, double x, double y) {
        if (!spec.falloffFull) return floor;
        const double cell = cellOf(grid);
        return plantingLevel(camera, center, std::sqrt(*spec.falloffFull / pi) * cell, cell, x, y, floor);
    };
    std::unordered_map<std::string, int> strides;
    const auto strideOf = [&](const Grid& grid, double block, int64_t bi, int64_t bj) {
        if (!spec.falloffFull) return 1;
        const auto key = jsString(grid.dx) + "," + jsString(grid.dy) + "|" + std::to_string(bi) + "," + std::to_string(bj);
        if (const auto it = strides.find(key); it != strides.end()) return it->second;
        const auto nearest = [&](Point p) -> Point {
            return {std::min(std::max(p[0], bi * block), (bi + 1) * block),
                    std::min(std::max(p[1], bj * block), (bj + 1) * block)};
        };
        const auto a = nearest({camera.x, camera.y});
        const auto b = nearest(center);
        const double lowest = std::min(levelAt(grid, a[0], a[1]), levelAt(grid, b[0], b[1]));
        const double exponent = std::max(
            0.0, std::min(std::floor(lowest - dither / 2 - hysteresis), std::log2(static_cast<double>(blockCells))));
        const int stride = static_cast<int>(std::pow(2.0, exponent));
        strides.emplace(key, stride);
        return stride;
    };

    struct Shown {
        PlantedPoint point;
        double level;
    };
    struct Candidate {
        const SourceFeature* feature;
        Shown shown;
    };
    std::vector<Candidate> candidates;
    const auto& features = gather.features(spec.source, spec.sourceLayer);
    for (const auto& feature : features) {
        std::vector<Shown> shown;
        if (feature.type() == FeatureType::Point) {
            const auto at = feature.point();
            if (!at) continue;
            const auto [lng, lat] = *at;
            shown.push_back({{lng,
                              lat,
                              static_cast<int32_t>(static_cast<int64_t>(jsRound(lng * 1e6))),
                              static_cast<int32_t>(static_cast<int64_t>(jsRound(lat * 1e6))),
                              false},
                             0});
        } else if (const auto grid = spec.grid(feature)) {
            const bool clear = spec.clear(feature);
            const Exclusions* ex = clear ? &exclusions.open() : nullptr;
            const double block = blockCells * grid->dx * mercatorMetre;
            const double sx = grid->dx * mercatorMetre, sy = grid->dy * mercatorMetre;
            for (const auto& piece : feature.pieces()) {
                const auto& polygons = piece.polygons;
                if (polygons.empty()) continue;
                const Bounds tile = piece.bounds;
                Bounds area = intersect(intersect(tile, extentOf(polygons)), viewBounds.value_or(tile));
                if (!spec.falloffFull && spec.budget) {
                    const double reach = std::sqrt(static_cast<double>(*spec.budget) / pi) * cellOf(*grid) *
                                         (floor ? 2 : 1) * 1.15;
                    area = intersect(area, {center[0] - reach, center[1] - reach, center[0] + reach, center[1] + reach});
                }
                for (auto bj = static_cast<int64_t>(std::floor(area.minY / block)); bj * block < area.maxY; bj++) {
                    for (auto bi = static_cast<int64_t>(std::floor(area.minX / block)); bi * block < area.maxX; bi++) {
                        const int stride = strideOf(*grid, block, bi, bj);
                        const Bounds bounds = intersect(tile, {bi * block, bj * block, (bi + 1) * block, (bj + 1) * block});
                        if (!(bounds.minX < bounds.maxX && bounds.minY < bounds.maxY)) continue;
                        for (const auto& polygon : polygons) {
                            for (const auto& p : plant(polygon, bounds, ex, *grid, stride)) {
                                const double level = levelAt(*grid, (p.i + 0.5) * sx, (p.j + 0.5) * sy);
                                const int64_t id = static_cast<int64_t>(p.i) * 67108864 + p.j;
                                const double slack = memory.wasShown.contains(id) ? hysteresis : 0;
                                const bool kept = spec.falloffFull
                                                      ? keeps(p.i, p.j, std::max(floor, level - slack), floor)
                                                      : latticeLevel(p.i, p.j) >= floor;
                                if (!kept) continue;
                                memory.nowShown.insert(id);
                                shown.push_back({p, level});
                            }
                        }
                    }
                }
            }
        }
        for (const auto& s : shown) {
            if (inView) {
                const auto [w, so, e, n] = *inView;
                if (s.point.lng < w || s.point.lng > e || s.point.lat < so || s.point.lat > n) continue;
            }
            candidates.push_back({&feature, s});
        }
    }
    if (!spec.falloffFull && spec.budget && candidates.size() > *spec.budget) {
        const double lngScale = std::cos(view.center[1] * pi / 180);
        const auto away = [&](const Candidate& c) {
            return std::pow((c.shown.point.lng - view.center[0]) * lngScale, 2) + std::pow(c.shown.point.lat - view.center[1], 2);
        };
        std::ranges::stable_sort(candidates, [&](const auto& a, const auto& b) { return away(a) < away(b); });
        candidates.resize(*spec.budget);
    }
    for (const auto& c : candidates) {
        const auto& p = c.shown.point;
        const PlantedPlace place{.interior = p.interior, .sparse = c.shown.level >= 1, .level = c.shown.level};
        if (auto made = spec.instance(*c.feature, p.lng, p.lat, p.i, p.j, place)) out.push_back(std::move(*made));
    }
}

ObjectInstance forestTree(double lng,
                          double lat,
                          int32_t i,
                          int32_t j,
                          const PlantedPlace& place,
                          const std::optional<std::string>& genus,
                          const std::optional<std::string>& leafType,
                          const std::function<bool(const std::string&)>& hasModel) {
    TreeFamily family;
    if (genus && !genus->empty()) {
        family = treeFamilyOf(*genus, "", "", leafType.value_or(""));
    } else {
        static const std::unordered_map<std::string, double> broadleafShare{
            {"broadleaved", 1}, {"leafless", 1}, {"mixed", 0.5}, {"needleleaved", 0}};
        const auto it = broadleafShare.find(leafType.value_or(""));
        const double share = it == broadleafShare.end() ? 0.7 : it->second;
        family = cellHash(i, j, 3) < share ? TreeFamily::Broadleaf : TreeFamily::Conifer;
    }
    static const std::unordered_map<TreeFamily, Range> heights{
        {TreeFamily::Broadleaf, {13, 26}},
        {TreeFamily::Conifer, {15, 30}},
        {TreeFamily::Pine, {17, 32}},
        {TreeFamily::Palm, {10, 20}},
        {TreeFamily::FanPalm, {10, 22}},
        {TreeFamily::DatePalm, {8, 15}},
        {TreeFamily::Blossom, {6, 11}},
    };
    const double g = std::max(0.0, std::min(place.level, 3.0));
    const double first = std::min(g, 1.0), rest = std::max(0.0, g - 1);
    const double growthHeight = (1 + (1.5 - 1) * first) * std::pow(1.12, rest);
    const double growthSpread = (1 + (1.25 - 1) * first) * std::pow(1.3, rest);
    const double height = lerp(heights.at(family), cellHash(i, j, 4)) * growthHeight;
    const auto& model = pick(treeModels(family), cellHash(i, j, 9));
    ObjectInstance instance;
    instance.lng = lng;
    instance.lat = lat;
    instance.height = height;
    instance.spread = height * lerp({1.1, 1.5}, cellHash(i, j, 5)) * growthSpread;
    instance.heading = cellHash(i, j, 6) * pi * 2;
    instance.shade = 0.84 + cellHash(i, j, 7) * 0.24;
    instance.tint = cellHash(i, j, 8);
    const std::string crown = model + "-crown";
    instance.model = place.interior && place.level < 1 && hasModel(crown) ? crown : model;
    return instance;
}

std::optional<ObjectInstance> areaObject(
    const std::string& kind, double lng, double lat, int32_t i, int32_t j, const std::optional<std::string>& shape) {
    const auto h = [&](int32_t salt) {
        return cellHash(i, j, salt);
    };
    static const std::vector<std::string> shrubs{"shrub-a", "shrub-b"};
    ObjectInstance o;
    o.lng = lng;
    o.lat = lat;
    if (kind == "shrubbery") {
        const double height = lerp({0.8, 1.5}, h(4));
        const bool clipped = shape == "box" || shape == "block";
        o.height = clipped ? 1 : height;
        o.spread = clipped ? 1.5 : height * lerp({1.2, 1.6}, h(5));
        o.heading = clipped ? 0 : h(6) * pi * 2;
        o.shade = 0.85 + h(7) * 0.2;
        o.tint = h(8);
        o.model = clipped ? "shrub-box" : pick(shrubs, h(9));
        return o;
    }
    if (kind == "flowerbed") {
        const double height = lerp({0.4, 0.6}, h(4));
        o.height = height;
        o.spread = height;
        o.heading = h(6) * pi * 2;
        o.shade = 0.9 + h(7) * 0.2;
        o.tint = h(8);
        o.model = "flowers";
        return o;
    }
    if (kind == "scrub" || kind == "shrub") {
        const double height = lerp(kind == "shrub" ? Range{1.5, 3} : Range{1, 2.6}, h(4));
        o.height = height;
        o.spread = height * lerp({1, 1.5}, h(5));
        o.heading = h(6) * pi * 2;
        o.shade = 0.85 + h(7) * 0.25;
        o.tint = h(8);
        o.model = pick(shrubs, h(9));
        return o;
    }
    return std::nullopt;
}

namespace {
constexpr double solarPitch = 8;
constexpr double solarSegment = 24;
constexpr double solarInset = 1;
constexpr double solarShortest = 3;
constexpr double solarHalfDepth = 1.5;
constexpr double solarCircumference = 2 * pi * 6371008.8;

std::vector<std::array<double, 2>> clearRuns(double x0, double x1, double y, const Exclusions* ex) {
    if (!ex) return {{x0, x1}};
    std::vector<std::array<double, 2>> runs;
    double from = x0;
    for (const auto& [a, b] : blockedAlong(*ex, y, x0, x1, solarHalfDepth * mercatorMetre)) {
        if (a > from) runs.push_back({from, std::min(a, x1)});
        from = std::max(from, b);
        if (from >= x1) break;
    }
    if (from < x1) runs.push_back({from, x1});
    return runs;
}
} // namespace

std::vector<SolarRow> solarRows(const std::vector<std::vector<Ring>>& polygons, const Bounds& bounds, const Exclusions* ex) {
    const double pitch = solarPitch * mercatorMetre, segment = solarSegment * mercatorMetre,
                 inset = solarInset * mercatorMetre;
    std::vector<SolarRow> out;
    for (const auto& rings : polygons) {
        if (rings.empty()) continue;
        double minY = inf, maxY = -inf;
        for (const auto& p : rings[0]) {
            minY = std::min(minY, p[1]);
            maxY = std::max(maxY, p[1]);
        }
        const auto j0 = static_cast<int64_t>(std::floor(std::max(minY, bounds.minY) / pitch));
        const auto j1 = static_cast<int64_t>(std::floor(std::min(maxY, bounds.maxY) / pitch));
        for (auto j = j0; j <= j1; j++) {
            const double y = (j + 0.5) * pitch;
            if (y < bounds.minY || y >= bounds.maxY) continue;
            const double lat = latOf(y);
            const double metres = solarCircumference * std::cos(lat * pi / 180);
            for (const auto& [a, b] : spansAt(rings, y)) {
                const double left = std::max(a + inset, bounds.minX);
                const double right = std::min(b - inset, bounds.maxX);
                if (right <= left) continue;
                for (const auto& [x0, x1] : clearRuns(left, right, y, ex)) {
                    if ((x1 - x0) / mercatorMetre < solarShortest) continue;
                    const double n = std::ceil((x1 - x0) / segment);
                    const double step = (x1 - x0) / n;
                    for (int k = 0; k < n; k++) out.push_back({lngOf(x0 + (k + 0.5) * step), lat, step * metres});
                }
            }
        }
    }
    return out;
}

ObjectInstance solarRow(const SolarRow& row) {
    ObjectInstance o;
    o.lng = row.lng;
    o.lat = row.lat;
    o.height = 2;
    o.spread = 2;
    o.length = row.length;
    o.heading = *bearingOf(Value(row.lat >= 0 ? 180.0 : 0.0));
    o.shade = 1;
    o.model = "solar-row";
    o.conform = true;
    o.conformAcross = solarPitch;
    return o;
}

} // namespace objects
} // namespace mln
