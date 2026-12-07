#include <mln/decks/beds.hpp>

#include <mln/decks/deck_geometry.hpp>

#include <algorithm>
#include <cmath>

namespace mln {
namespace decks {

namespace {

/// Metres over its baked ground a grounded end may stand; the bake pins one to it.
constexpr double atGrade = 1.5;
/// Rounding room for a pixel on a footprint's edge, a few centimetres in mercator units.
constexpr double slack = 1e-9;

/// The heights a bed takes out from a deck end at `z`, a metre apart, until it meets the natural ground.
std::optional<std::vector<double>> profileOf(const Point& at,
                                             const Point& out,
                                             double z,
                                             const NaturalGround& natural) {
    const double scale = metresPerUnit(at[1]);
    std::vector<double> profile{z};
    for (int k = 1; k <= bedReach.reach; k++) {
        const auto n = natural({at[0] + (out[0] * k) / scale, at[1] + (out[1] * k) / scale});
        if (!n) return std::nullopt;
        if (std::isnan(*n)) break;
        const double reach = bedReach.grade * k;
        profile.push_back(z + std::min(reach, std::max(-reach, *n - z)));
        if (std::abs(*n - z) <= reach) break;
    }
    return profile;
}

struct Placed {
    double along;
    double across;
};

std::optional<Placed> placeOn(const Bed& bed, const Point& p) {
    const double scale = metresPerUnit(bed.at[1]);
    const double dx = (p[0] - bed.at[0]) * scale;
    const double dy = (p[1] - bed.at[1]) * scale;
    const double along = dx * bed.out[0] + dy * bed.out[1];
    const double across = std::abs(dx * bed.out[1] - dy * bed.out[0]);
    if (along < -bedReach.bankOut || along > static_cast<double>(bed.profile.size()) - 1 ||
        across > bed.half + bedReach.shoulder + bedReach.bankOut) {
        return std::nullopt;
    }
    return Placed{.along = along, .across = across};
}

std::optional<double> nearestBed(const std::vector<const Bed*>& beds, const Point& p, double ground) {
    std::optional<Placed> best;
    std::optional<double> bestZ;
    for (const Bed* bed : beds) {
        const auto on = placeOn(*bed, p);
        if (!on || (best && on->across >= best->across)) continue;
        if (const auto z = bedHeight(*bed, p, ground)) {
            best = on;
            bestZ = z;
        }
    }
    return bestZ;
}

class BedCarving final : public terrain::Carving {
public:
    BedCarving(std::shared_ptr<const std::vector<Bed>> beds_, std::size_t i_)
        : Carving(toTerrain((*beds_)[i_].bounds)),
          beds(std::move(beds_)),
          i(i_) {}

    bool carve(terrain::Elevation& tile, const CanonicalTileID& id) const override {
        return bedTile(tile, id, (*beds)[i].bounds, *beds);
    }

private:
    static terrain::Bounds toTerrain(const Bounds& b) {
        return {.minX = b.minX, .minY = b.minY, .maxX = b.maxX, .maxY = b.maxY};
    }

    const std::shared_ptr<const std::vector<Bed>> beds;
    const std::size_t i;
};

} // namespace

std::vector<Bed> bedsOf(std::span<const Stand* const> stands, const NaturalGround& natural) {
    std::vector<Bed> beds;
    for (const Stand* stand : stands) {
        const auto& [chain, surface] = *stand;
        const auto& points = surface.points;
        const auto& z = surface.z;
        const auto& ground = surface.ground;
        if (chain.kind != WayKind::Road || points.size() < 2) continue;
        for (const int end : {0, 1}) {
            const std::size_t i = end ? points.size() - 1 : 0;
            // A tile's piece of a deck keeps the whole deck's flags, so an end cut mid-span still reads as grounded.
            if (!chain.grounded[end] ||
                (ground && ground->size() == points.size() && std::abs(z[i] - (*ground)[i]) > atGrade)) {
                continue;
            }
            const Point at = points[i];
            const Point inner = points[end ? i - 1 : 1];
            const double length = std::hypot(at[0] - inner[0], at[1] - inner[1]);
            if (length == 0 || std::isnan(length)) continue;
            const Point out{(at[0] - inner[0]) / length, (at[1] - inner[1]) / length};
            auto profile = profileOf(at, out, z[i], natural);
            if (!profile) continue;
            const double half = std::max(chain.edges[0], chain.edges[1]);
            const double scale = metresPerUnit(at[1]);
            const auto reach = static_cast<double>(profile->size() - 1);
            const Point tip{at[0] + (out[0] * reach) / scale, at[1] + (out[1] * reach) / scale};
            Bed bed{.key = pointKey(at),
                    .at = at,
                    .out = out,
                    .half = half,
                    .profile = std::move(*profile),
                    .bounds = boundsOf({at, tip}, half + bedReach.shoulder + bedReach.bankOut),
                    .footprint = {}};
            bed.footprint = footprintOf(bed);
            beds.push_back(std::move(bed));
        }
    }
    return beds;
}

Bounds footprintOf(const Bed& bed) {
    const double scale = metresPerUnit(bed.at[1]);
    const double across = bed.half + bedReach.shoulder + bedReach.bankOut;
    std::vector<Point> corners;
    for (const double along : {-bedReach.bankOut, static_cast<double>(bed.profile.size()) - 1}) {
        for (const double side : {-across, across}) {
            corners.push_back({bed.at[0] + (along * bed.out[0] + side * bed.out[1]) / scale,
                               bed.at[1] + (along * bed.out[1] - side * bed.out[0]) / scale});
        }
    }
    return boundsOf(corners);
}

std::optional<double> bedHeight(const Bed& bed, const Point& p, double ground) {
    const auto on = placeOn(bed, p);
    if (!on) return std::nullopt;
    const auto& profile = bed.profile;
    const double s = std::max(0.0, on->along);
    const double top = [&] {
        if (profile.size() < 2) return profile[0];
        const double k = std::min(static_cast<double>(profile.size()) - 2, std::floor(s));
        const auto j = static_cast<std::size_t>(k);
        return profile[j] + (profile[j + 1] - profile[j]) * (s - k);
    }();
    const double give = std::max(bedReach.bank * (on->across - bed.half - bedReach.shoulder),
                                 -bedReach.under * on->along);
    if (give <= 0) return top;
    return std::min(top + give, std::max(top - give, ground));
}

std::optional<double> onBeds(std::span<const Bed> beds, const Point& p, double ground) {
    std::vector<const Bed*> all;
    all.reserve(beds.size());
    for (const auto& bed : beds) all.push_back(&bed);
    return nearestBed(all, p, ground);
}

bool bedTile(terrain::Elevation& tile, const CanonicalTileID& id, const Bounds& bounds, const std::vector<Bed>& beds) {
    const double n = std::exp2(id.z);
    const double tx = id.x;
    const double ty = id.y;
    const auto dim = static_cast<double>(tile.dim());
    const auto border = static_cast<double>(tile.border());
    const auto px = [&](double v, double t) {
        return (v * n - t) * dim;
    };
    const double x0 = std::max(-border, std::floor(px(bounds.minX, tx)));
    const double x1 = std::min(dim + border - 1, std::ceil(px(bounds.maxX, tx)));
    const double y0 = std::max(-border, std::floor(px(bounds.minY, ty)));
    const double y1 = std::min(dim + border - 1, std::ceil(px(bounds.maxY, ty)));
    const double left = (tx + x0 / dim) / n;
    const double right = (tx + x1 / dim) / n;
    const double top = (ty + y0 / dim) / n;
    const double bottom = (ty + y1 / dim) / n;
    // Only the beds that reach these pixels: a city's worth of deck ends tested per pixel is most of the cost.
    std::vector<const Bed*> near;
    for (const auto& bed : beds) {
        const auto& box = bed.footprint;
        if (box.minX - slack <= right && box.maxX + slack >= left && box.minY - slack <= bottom &&
            box.maxY + slack >= top) {
            near.push_back(&bed);
        }
    }
    if (near.empty()) return false;
    bool changed = false;
    for (double y = y0; y <= y1; y++) {
        for (double x = x0; x <= x1; x++) {
            const auto ix = static_cast<int32_t>(x);
            const auto iy = static_cast<int32_t>(y);
            const double ground = tile.get(ix, iy);
            const auto next = nearestBed(near, {(tx + x / dim) / n, (ty + y / dim) / n}, ground);
            if (!next || std::abs(*next - ground) < 0.01) continue;
            tile.set(ix, iy, *next);
            changed = true;
        }
    }
    return changed;
}

terrain::CarvingPtr bedCarving(std::shared_ptr<const std::vector<Bed>> beds, std::size_t i) {
    return std::make_shared<const BedCarving>(std::move(beds), i);
}

} // namespace decks
} // namespace mln
