#include <mln/decks/deck_surface_index.hpp>

#include <mln/decks/deck_geometry.hpp>

#include <algorithm>
#include <cmath>

namespace mln {
namespace decks {

namespace {

/// Mercator units per cell of the parts' grid, about 300 m, and cells to a row, more than the world holds.
constexpr double partCell = 1.0 / (1 << 17);
constexpr int64_t partRow = 1 << 18;

/// The bounds of every surface a mesh's decks stand on; nullopt where one has none and so cannot be skipped.
std::optional<Bounds> standBounds(const std::vector<Stand>& stands) {
    if (stands.empty()) return Bounds{.minX = 1, .minY = 1, .maxX = 0, .maxY = 0};
    Bounds all{.minX = 1, .minY = 1, .maxX = 0, .maxY = 0};
    bool first = true;
    for (const auto& stand : stands) {
        if (!stand.surface.bounds) return std::nullopt;
        const auto& b = *stand.surface.bounds;
        all = first ? b
                    : Bounds{.minX = std::min(all.minX, b.minX),
                             .minY = std::min(all.minY, b.minY),
                             .maxX = std::max(all.maxX, b.maxX),
                             .maxY = std::max(all.maxY, b.maxY)};
        first = false;
    }
    return all;
}

int64_t cellOf(double v) {
    return static_cast<int64_t>(std::floor(v / partCell));
}

} // namespace

DeckSurfaceIndex::DeckSurfaceIndex(std::vector<Part> parts_, double exaggeration_, uint64_t version_)
    : exaggeration(exaggeration_),
      version(version_) {
    parts.reserve(parts_.size());
    for (auto& part : parts_) {
        Indexed indexed{.part = std::move(part), .bounds = std::nullopt, .stands = {}};
        indexed.bounds = standBounds(indexed.part.mesh->stands);
        for (const auto& stand : indexed.part.mesh->stands) indexed.stands.push_back(indexStand(stand));
        parts.push_back(std::move(indexed));
    }
    for (std::size_t i = 0; i < parts.size(); i++) {
        const auto& b = parts[i].bounds;
        if (!b) {
            anywhere.push_back(i);
            continue;
        }
        for (int64_t cx = cellOf(b->minX); cx <= cellOf(b->maxX); cx++) {
            for (int64_t cy = cellOf(b->minY); cy <= cellOf(b->maxY); cy++) cells[cx * partRow + cy].push_back(i);
        }
    }
}

std::vector<const DeckSurfaceIndex::Indexed*> DeckSurfaceIndex::partsNear(const Point& p) const {
    std::vector<const Indexed*> near;
    if (const auto it = cells.find(cellOf(p[0]) * partRow + cellOf(p[1])); it != cells.end()) {
        for (const auto i : it->second) near.push_back(&parts[i]);
    }
    for (const auto i : anywhere) near.push_back(&parts[i]);
    return near;
}

double DeckSurfaceIndex::drawnAt(const StandHit& hit) const {
    return hit.z + (exaggeration - 1) * hit.lift;
}

std::optional<double> DeckSurfaceIndex::surfaceAt(double lng, double lat) const {
    const auto point = mercator(lng, lat);
    std::optional<StandHit> best;
    for (const auto* part : partsNear(point)) {
        if (part->bounds && !holds(*part->bounds, point)) continue;
        const auto hit = standing(part->stands, point, std::nullopt);
        if (hit && (!best || hit->z > best->z)) best = hit;
    }
    if (!best) return std::nullopt;
    return drawnAt(*best);
}

std::optional<double> DeckSurfaceIndex::standOn(double lng,
                                                double lat,
                                                std::optional<std::array<double, 2>> along) const {
    const auto point = mercator(lng, lat);
    std::optional<StandHit> best;
    for (const auto* part : partsNear(point)) {
        if (part->bounds && !holds(*part->bounds, point)) continue;
        const auto hit = standing(part->stands, point, along);
        if (!hit) continue;
        const auto& mesh = *part->part.mesh;
        if (!(along && runsWith(mesh.tracks, point, *along, 1)) && hit->height < boxMin &&
            underWay(mesh.under, point, along)) {
            continue;
        }
        if (!best || hit->z > best->z) best = hit;
    }
    if (!best) return std::nullopt;
    return drawnAt(*best);
}

std::vector<const Stand*> DeckSurfaceIndex::stands() const {
    std::vector<const Stand*> out;
    for (const auto& part : parts) {
        for (const auto& stand : part.part.mesh->stands) out.push_back(&stand);
    }
    return out;
}

} // namespace decks
} // namespace mln
