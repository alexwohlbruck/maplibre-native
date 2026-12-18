#include <mln/decks/route_overlay.hpp>

#include <mln/decks/deck_geometry.hpp>
#include <mln/decks/deck_surface.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>

namespace mln {
namespace decks {

namespace {

/// Searched on from a little behind the last point, so a line that doubles back on itself still finds its way.
constexpr double measureSlackMetres = 30;

/// How closely a route must run with a deck to ride it rather than pass over or under it, as a cosine.
const double ridesAligned = std::cos(30 * std::numbers::pi / 180);

struct Pass {
    double width;
    double lift;
    uint8_t material;
};
constexpr std::array<Pass, 2> passes{
    {{.width = 4.4, .lift = 0.06, .material = 16}, {.width = 3, .lift = 0.08, .material = 15}}};

/// Metres along its route at each point, or -1 where the line has no measure.
std::vector<double> measured(const std::vector<Point>& points, const RouteLine& line) {
    if (!line.measure) return std::vector<double>(points.size(), -1);
    std::vector<double> out;
    out.reserve(points.size());
    double from = 0;
    for (const auto& p : points) {
        const auto [lng, lat] = unmercator(p);
        const double s = line.measure(lng, lat, from);
        from = std::max(0.0, s - measureSlackMetres);
        out.push_back(s);
    }
    return out;
}

/// Whether the line from `a` to `b` runs with the deck segment under a hit, either way along it.
bool runsAlong(const DeckSurface& surface, const Hit& hit, const Point& a, const Point& b) {
    const auto& p = surface.points[hit.segment - 1];
    const auto& q = surface.points[hit.segment];
    const double dot = (b[0] - a[0]) * (q[0] - p[0]) + (b[1] - a[1]) * (q[1] - p[1]);
    return std::abs(dot) >= ridesAligned * std::hypot(b[0] - a[0], b[1] - a[1]) * std::hypot(q[0] - p[0], q[1] - p[1]);
}

} // namespace

std::vector<Point> besideLine(const std::vector<Point>& points, double metres) {
    if (metres == 0 || std::isnan(metres) || points.size() < 2) return points;
    std::vector<Point> out;
    out.reserve(points.size());
    for (std::size_t i = 0; i < points.size(); i++) {
        const auto& p = points[i];
        const auto& a = points[i > 0 ? i - 1 : 0];
        const auto& b = points[std::min(points.size() - 1, i + 1)];
        const double length = std::hypot(b[0] - a[0], b[1] - a[1]);
        if (length == 0 || std::isnan(length)) {
            out.push_back(p);
            continue;
        }
        const double scale = metres / metresPerUnit(p[1]) / length;
        // Mercator y runs south, so the right of (dx, dy) is (-dy, dx).
        out.push_back({p[0] - (b[1] - a[1]) * scale, p[1] + (b[0] - a[0]) * scale});
    }
    return out;
}

std::vector<std::vector<RouteSpan>> routeOverlay(std::vector<RouteVertex>& out,
                                                 const std::vector<RouteLine>& lines,
                                                 const std::vector<const DeckSurface*>& surfaces,
                                                 const Point& origin) {
    std::vector<std::vector<RouteSpan>> laid(lines.size());
    if (surfaces.empty()) return laid;
    std::vector<Point> all;
    double widest = -std::numeric_limits<double>::infinity();
    for (const auto* surface : surfaces) {
        all.insert(all.end(), surface->points.begin(), surface->points.end());
        widest = std::max(widest, surface->width);
    }
    const Bounds bounds = boundsOf(all, widest);

    std::vector<std::vector<Point>> dense;
    std::vector<std::size_t> runLine;
    for (std::size_t l = 0; l < lines.size(); l++) {
        for (const auto& run : clip(lines[l].points, bounds)) {
            dense.push_back(besideLine(densify(run, 3), lines[l].offset));
            runLine.push_back(l);
        }
    }
    const auto under = onOwnDeck(dense, {}, surfaces, surfaceIndex(surfaces), {.centred = true}).under.lines;

    for (std::size_t k = 0; k < dense.size(); k++) {
        const auto& line = dense[k];
        const RouteLine& route = lines[runLine[k]];
        const std::size_t n = line.size();
        const auto along = measured(line, route);
        std::vector<std::optional<Hit>> hits(n);
        for (std::size_t i = 0; i < n; i++) {
            const auto& hit = under[k][i];
            if (!hit || (route.rides && along[i] >= 0 && !route.rides(along[i]))) continue;
            if (runsAlong(*surfaces[hit->deck], *hit, line[i > 0 ? i - 1 : 0], line[std::min(n - 1, i + 1)]))
                hits[i] = hit;
        }

        auto& spans = laid[runLine[k]];
        std::optional<std::size_t> span;
        for (std::size_t i = 1; i < n; i++) {
            if (!hits[i - 1] || !hits[i] || along[i - 1] < 0 || along[i] < 0) {
                span.reset();
            } else if (span) {
                // Either way along the measure, as a route drawn against it runs.
                spans[*span][0] = std::min(spans[*span][0], along[i]);
                spans[*span][1] = std::max(spans[*span][1], along[i]);
            } else {
                spans.push_back({std::min(along[i - 1], along[i]), std::max(along[i - 1], along[i])});
                span = spans.size() - 1;
            }
        }

        for (const auto& [width, lift, material] : passes) {
            for (std::size_t i = 1; i < n; i++) {
                const auto& a = line[i - 1];
                const auto& b = line[i];
                const auto& ha = hits[i - 1];
                const auto& hb = hits[i];
                const double length = std::hypot(b[0] - a[0], b[1] - a[1]);
                if (!ha || !hb || length == 0 || std::isnan(length)) continue;
                const double scale = 1 / metresPerUnit(a[1]);
                const double nx = -(b[1] - a[1]) / length * scale;
                const double ny = (b[0] - a[0]) / length * scale;
                struct Corner {
                    const Point& p;
                    const Hit& hit;
                    double side;
                    double s;
                };
                const std::array<Corner, 4> corners{{{a, *ha, 1, along[i - 1]},
                                                     {a, *ha, -1, along[i - 1]},
                                                     {b, *hb, -1, along[i]},
                                                     {b, *hb, 1, along[i]}}};
                for (const std::size_t j : {0, 1, 2, 0, 2, 3}) {
                    const auto& [p, hit, side, s] = corners[j];
                    const DeckSurface& surface = *surfaces[hit.deck];
                    const Point corner{p[0] + nx * side * width / 2, p[1] + ny * side * width / 2};
                    // On the drawn top under the corner: a top tilted across would otherwise cover the route's low edge
                    const double z = topZ(surface, hit.segment, corner).value_or(hit.z);
                    out.push_back({
                        .position = {static_cast<float>(corner[0] - origin[0]),
                                     static_cast<float>(corner[1] - origin[1]),
                                     static_cast<float>((z + lift) * scale)},
                        .normal = {0, 0, 127, 0},
                        .slots = {material, material, 0, 0},
                        .bias = static_cast<float>(atHit(surface.bias, hit)),
                        .spread = {static_cast<float>(nx * side),
                                   static_cast<float>(ny * side),
                                   static_cast<float>(width / 2)},
                        .lift = static_cast<float>((surface.lift ? atHit(surface.lift, hit) : z + lift) * scale),
                        .along = static_cast<float>(s),
                    });
                }
            }
        }
    }
    return laid;
}

} // namespace decks
} // namespace mln
