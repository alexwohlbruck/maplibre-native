#include <mln/tunnels/tunnel_build.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace mln {
namespace tunnels {

namespace {

/// How far past its wall the ground is carved to a cut's floor, and how far out it banks up to meet the ground
constexpr std::array<double, 2> carve{0.5, 4};
/// How far behind a headwall's face the floor is carved, so the ground rises inside it rather than in front
constexpr double sill = 3;
/// How far back over a bore the ground is filled to its headwall's top, in metres, before it falls away
constexpr std::array<double, 2> backfillReach{4.5, 6};

template <typename T>
std::vector<T> slice(const std::vector<T>& values, std::size_t from, std::size_t to) {
    return {values.begin() + static_cast<std::ptrdiff_t>(from), values.begin() + static_cast<std::ptrdiff_t>(to)};
}

std::vector<double> scaled(const std::vector<double>& values, double k) {
    std::vector<double> out;
    out.reserve(values.size());
    for (const double v : values) out.push_back(v * k);
    return out;
}

bool holds(const terrain::Bounds& b, const Point& p) {
    return p[0] >= b.minX && p[0] <= b.maxX && p[1] >= b.minY && p[1] <= b.maxY;
}

} // namespace

std::vector<terrain::Footprint> carvingFor(const ServedCut& served) {
    const auto& points = served.points;
    const auto at = served.at;
    const auto& edges = served.edges;
    const auto& cut = served.cut;
    const auto& cover = served.cover;
    const auto fromPortal = slice(points, at, points.size());
    const Point sillAt = truncate(fromPortal, sill).back();
    const terrain::Sides wall{edges[0] + kerb, edges[1] + kerb};
    const auto out = [&](double m) {
        return terrain::Sides{wall[0] + m, wall[1] + m};
    };
    const auto lane = slice(cut.floor, cut.open, at + 1);
    std::array<std::vector<double>, 2> tops;
    for (std::size_t side = 0; side < 2; side++) {
        tops[side] = slice(cut.walls[side], cut.open, at + 1);
        tops[side].push_back(cut.walls[side][at]);
    }
    // Over the whole bore drawn, up to the ground it lies under; the bore's samples past the sill, so none falls on
    // it and leaves a piece of no length
    const auto bore = cover ? fromPortal : truncate(fromPortal, backfillReach[1]);
    const auto boreAlong = along(bore);
    std::vector<std::size_t> inBore;
    for (std::size_t k = 1; k < bore.size(); k++) {
        if (boreAlong[k] > sill + 0.1) inBore.push_back(k);
    }
    std::vector<Point> over{sillAt};
    std::vector<double> lid{cover ? (*cover)[0] : -std::numeric_limits<double>::infinity()};
    for (const auto k : inBore) {
        over.push_back(bore[k]);
        lid.push_back(cover ? (*cover)[k] : -std::numeric_limits<double>::infinity());
    }
    const auto overAlong = along(over);
    std::vector<double> crown;
    for (std::size_t k = 0; k < over.size(); k++) {
        crown.push_back(
            std::max(lid[k], cut.crown - std::max(0.0, overAlong[k] + sill - backfillReach[0]) * terrain::cutBank));
    }
    auto cutPoints = slice(points, cut.open, at + 1);
    cutPoints.push_back(sillAt);
    auto cutFloor = lane;
    cutFloor.push_back(lane.back());
    std::vector<terrain::Footprint> footprints{
        terrain::footprint(std::move(cutPoints), std::move(cutFloor), tops, out(carve[0]), out(margin), out(carve[1]))};
    if (over.size() < 2) return footprints;
    // The ground over the bore, filled up to meet the headwall's top from behind
    footprints.push_back(terrain::footprint(
        over, crown, {crown, crown}, out(margin), out(margin), out(margin + backfillReach[1]), true));
    return footprints;
}

terrain::Footprint backfill(const HeadwallJoin& join, const Point& origin, double exaggeration) {
    std::vector<Point> points{{join.from[0] + origin[0], join.from[1] + origin[1]},
                              {join.to[0] + origin[0], join.to[1] + origin[1]}};
    const double ex = join.to[0] - join.from[0], ey = join.to[1] - join.from[1];
    const bool backLeft = join.behind[0] * -ey + join.behind[1] * ex >= 0;
    const auto side = [&](double m) {
        return backLeft ? terrain::Sides{m, 0} : terrain::Sides{0, m};
    };
    const double height = join.top / exaggeration;
    return terrain::footprint(std::move(points),
                              {height, height},
                              {std::vector<double>{height, height}, std::vector<double>{height, height}},
                              side(headwallDepth),
                              side(headwallDepth),
                              side(headwallDepth + backfillReach[1]),
                              true);
}

BuiltTunnels buildTunnels(const std::vector<ServedCut>& cuts,
                          const Point& origin,
                          double exaggeration,
                          const TunnelColors& colors,
                          const std::vector<terrain::ServedBed>& beds) {
    BuiltTunnels built;
    for (const auto& bed : beds) built.footprints.emplace_back(bed.key, terrain::bedCarving(bed));
    const auto floorColor = [&](BoreKind kind) -> Rgb {
        switch (kind) {
            case BoreKind::Road:
                return colors.surface;
            case BoreKind::Path:
                return colors.concrete;
            case BoreKind::Rail:
                return {colors.concrete[0] * 0.8, colors.concrete[1] * 0.8, colors.concrete[2] * 0.8};
        }
        return colors.surface;
    };
    for (const auto& s : cuts) {
        const Cut drawn{.floor = scaled(s.cut.floor, exaggeration),
                        .walls = {scaled(s.cut.walls[0], exaggeration), scaled(s.cut.walls[1], exaggeration)},
                        .open = s.cut.open,
                        .crown = s.cut.crown * exaggeration,
                        .headroom = s.cut.headroom * exaggeration,
                        .base = s.cut.base * exaggeration};
        const auto from = built.mesh.floor.vertexCount();
        portalMesh(s.points,
                   s.at,
                   s.edges,
                   drawn,
                   origin,
                   {.surface = floorColor(s.kind),
                    .concrete = colors.concrete,
                    .parapet = colors.parapet,
                    .bore = colors.concrete},
                   built.mesh,
                   s.face,
                   s.piers,
                   s.under);
        built.floors.push_back(
            {.from = from, .to = built.mesh.floor.vertexCount(), .ends = {s.points[s.cut.open], s.points[s.at]}});
        auto footprints = carvingFor(s);
        for (std::size_t i = 0; i < footprints.size(); i++) {
            built.footprints.emplace_back(s.key + "|" + std::to_string(i), std::move(footprints[i]));
        }
    }
    std::vector<std::pair<std::string, std::vector<Headwall>>> shared;
    for (const auto& s : cuts) {
        if (!s.shared) continue;
        const auto frame = headwallFrame(s.points, s.at, s.edges, origin, s.face);
        const Headwall wall{.corners = frame.corners,
                            .heading = frame.heading,
                            .scale = frame.scale,
                            .top = s.cut.crown * exaggeration,
                            .foot = (std::min(s.cut.floor[s.at], s.cut.base) - 0.5) * exaggeration};
        const auto it = std::ranges::find(shared, *s.shared, &std::pair<std::string, std::vector<Headwall>>::first);
        if (it != shared.end()) {
            it->second.push_back(wall);
        } else {
            shared.emplace_back(*s.shared, std::vector<Headwall>{wall});
        }
    }
    for (const auto& [key, walls] : shared) {
        if (walls.size() < 2) continue;
        const auto joins = joinHeadwalls(walls,
                                         {.surface = colors.surface,
                                          .concrete = colors.concrete,
                                          .parapet = colors.parapet,
                                          .bore = colors.concrete},
                                         built.mesh);
        for (std::size_t i = 0; i < joins.size(); i++) {
            built.footprints.emplace_back(key + "|join" + std::to_string(i), backfill(joins[i], origin, exaggeration));
        }
    }
    return built;
}

std::vector<FloorRange> exposedFloors(const std::vector<FloorRange>& floors,
                                      const std::vector<terrain::Bounds>& carvedTiles) {
    std::vector<FloorRange> out;
    for (const auto& floor : floors) {
        const bool carved = std::ranges::all_of(floor.ends, [&](const Point& p) {
            return std::ranges::any_of(carvedTiles, [&](const terrain::Bounds& b) { return holds(b, p); });
        });
        if (!carved) out.push_back(floor);
    }
    return out;
}

} // namespace tunnels
} // namespace mln
