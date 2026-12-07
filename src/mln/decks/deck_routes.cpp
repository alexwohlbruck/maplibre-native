#include <mln/decks/deck_routes.hpp>

#include <mln/decks/deck_geometry.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace mln {
namespace decks {

namespace {

std::size_t segmentIndexAt(const std::vector<double>& c, double s) {
    if (c.size() < 2 || s <= c[0]) return 0;
    if (s >= c.back()) return c.size() - 2;
    std::size_t lo = 0;
    std::size_t hi = c.size() - 1;
    while (hi - lo > 1) {
        const std::size_t mid = (lo + hi) >> 1;
        if (c[mid] <= s)
            lo = mid;
        else
            hi = mid;
    }
    return lo;
}

} // namespace

double distanceAlong(
    const std::vector<LatLng>& points, const std::vector<double>& cumulative, double lng, double lat, double from) {
    if (points.empty() || cumulative.size() != points.size()) return 0;
    if (points.size() == 1) return cumulative[0];
    const std::size_t start = segmentIndexAt(cumulative, from);
    double best = cumulative[start];
    double bestD2 = std::numeric_limits<double>::infinity();
    const double cosLat = std::cos(lat * std::numbers::pi / 180);
    for (std::size_t i = start; i + 1 < points.size(); i++) {
        const double ax = points[i].longitude() * cosLat;
        const double bx = points[i + 1].longitude() * cosLat;
        const double px = lng * cosLat;
        const double dx = bx - ax;
        const double dy = points[i + 1].latitude() - points[i].latitude();
        const double length2 = dx * dx + dy * dy;
        double t = length2 > 0 ? ((px - ax) * dx + (lat - points[i].latitude()) * dy) / length2 : 0;
        t = std::clamp(t, 0.0, 1.0);
        const double ex = ax + dx * t - px;
        const double ey = points[i].latitude() + dy * t - lat;
        const double d2 = ex * ex + ey * ey;
        if (d2 < bestD2 - 1e-12) {
            best = cumulative[i] + (cumulative[i + 1] - cumulative[i]) * t;
            bestD2 = d2;
            if (d2 < 1e-14) break;
        }
    }
    return best;
}

RouteLine routeLineOf(const DeckRoute& route) {
    RouteLine line;
    line.points.reserve(route.line.size());
    for (const auto& p : route.line) line.points.push_back(mercator(p.longitude(), p.latitude()));
    line.offset = route.offset;
    if (route.distances.size() == route.line.size() && !route.line.empty()) {
        line.measure = [points = route.line, distances = route.distances](double lng, double lat, double from) {
            return distanceAlong(points, distances, lng, lat, from);
        };
    }
    if (!route.rides.empty()) {
        line.rides = [spans = route.rides](double s) {
            return std::ranges::any_of(spans, [&](const DeckRouteSpan& span) { return s >= span[0] && s <= span[1]; });
        };
    }
    return line;
}

} // namespace decks
} // namespace mln
