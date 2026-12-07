#include <mln/decks/footprints.hpp>

#include <mln/decks/deck_geometry.hpp>

#include <algorithm>
#include <cmath>

namespace mln {
namespace decks {

namespace {

/// Metres a deck's footprint reaches past its widest edge and its ends, so a way drawn off its centreline still lies
/// inside.
constexpr double slack = 2;

mapbox::geometry::polygon<double> footprintOf(const std::vector<Point>& points, const std::array<double, 2>& edges) {
    const double reach = (std::max(edges[0], edges[1]) + slack) / metresPerUnit(points[0][1]);
    const auto unit = [reach](const Point& a, const Point& b) {
        const double hypot = std::hypot(b[0] - a[0], b[1] - a[1]);
        const double length = hypot == 0 || std::isnan(hypot) ? 1 : hypot;
        return Point{((b[0] - a[0]) / length) * reach, ((b[1] - a[1]) / length) * reach};
    };
    const auto& first = points.front();
    const auto& last = points.back();
    const Point head = unit(points[1], first);
    const Point tail = unit(points[points.size() - 2], last);
    std::vector<Point> line;
    line.reserve(points.size() + 2);
    line.push_back({first[0] + head[0], first[1] + head[1]});
    line.insert(line.end(), points.begin(), points.end());
    line.push_back({last[0] + tail[0], last[1] + tail[1]});

    std::vector<Point> across;
    across.reserve(line.size());
    for (std::size_t i = 0; i < line.size(); i++) {
        const auto [dx, dy] = unit(line[i == 0 ? 0 : i - 1], line[std::min(line.size() - 1, i + 1)]);
        across.push_back({-dy, dx});
    }
    mapbox::geometry::linear_ring<double> ring;
    ring.reserve(line.size() * 2 + 1);
    const auto lngLat = [](double x, double y) {
        const auto [lng, lat] = unmercator({x, y});
        return mapbox::geometry::point<double>{lng, lat};
    };
    for (std::size_t i = 0; i < line.size(); i++) {
        ring.push_back(lngLat(line[i][0] + across[i][0], line[i][1] + across[i][1]));
    }
    for (std::size_t i = line.size(); i-- > 0;) {
        ring.push_back(lngLat(line[i][0] - across[i][0], line[i][1] - across[i][1]));
    }
    ring.push_back(ring.front());
    return {std::move(ring)};
}

} // namespace

mapbox::geometry::multi_polygon<double> deckFootprints(std::span<const DeckLine> decks) {
    mapbox::geometry::multi_polygon<double> out;
    for (const auto& [points, edges] : decks) {
        if (points.size() >= 2) out.push_back(footprintOf(points, edges));
    }
    return out;
}

mapbox::geometry::multi_polygon<double> deckFootprints(std::span<const Chain* const> chains) {
    mapbox::geometry::multi_polygon<double> out;
    for (const Chain* chain : chains) {
        if (chain->points.size() >= 2) out.push_back(footprintOf(chain->points, chain->edges));
    }
    return out;
}

} // namespace decks
} // namespace mln
