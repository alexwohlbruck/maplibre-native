#include <mln/text/symbol_clip.hpp>
#include <mln/util/constants.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace mln {

namespace {

Point<double> mercator(const Point<double>& lngLat) {
    return {(180.0 + lngLat.x) / 360.0,
            (180.0 - (180.0 / std::numbers::pi) *
                         std::log(std::tan(std::numbers::pi / 4.0 + lngLat.y * std::numbers::pi / 360.0))) /
                360.0};
}

SymbolClip::ClipPolygon clipPolygon(const Polygon<double>& polygon) {
    constexpr double inf = std::numeric_limits<double>::infinity();
    SymbolClip::ClipPolygon clip{.minX = inf, .minY = inf, .maxX = -inf, .maxY = -inf, .rings = {}};
    for (const auto& ring : polygon) {
        auto& points = clip.rings.emplace_back();
        points.reserve(ring.size());
        for (const auto& lngLat : ring) {
            const auto p = mercator(lngLat);
            points.push_back(p);
            clip.minX = std::min(clip.minX, p.x);
            clip.minY = std::min(clip.minY, p.y);
            clip.maxX = std::max(clip.maxX, p.x);
            clip.maxY = std::max(clip.maxY, p.y);
        }
    }
    return clip;
}

/// Even-odd over every ring, so holes count
bool contains(const SymbolClip::ClipPolygon& polygon, const Point<double>& p) {
    if (p.x < polygon.minX || p.x > polygon.maxX || p.y < polygon.minY || p.y > polygon.maxY) return false;
    bool inside = false;
    for (const auto& ring : polygon.rings) {
        for (std::size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
            const auto& a = ring[i];
            const auto& b = ring[j];
            if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) {
                inside = !inside;
            }
        }
    }
    return inside;
}

/// Whether a and b lie strictly on opposite sides of the line through c and d
bool twoSided(const Point<double>& a, const Point<double>& b, const Point<double>& c, const Point<double>& d) {
    const double side1 = (a.x - c.x) * (d.y - c.y) - (d.x - c.x) * (a.y - c.y);
    const double side2 = (b.x - c.x) * (d.y - c.y) - (d.x - c.x) * (b.y - c.y);
    return (side1 > 0 && side2 < 0) || (side1 < 0 && side2 > 0);
}

bool crosses(const SymbolClip::ClipPolygon& polygon, const Point<double>& a, const Point<double>& b) {
    for (const auto& ring : polygon.rings) {
        for (std::size_t i = 0; i + 1 < ring.size(); ++i) {
            if (twoSided(a, b, ring[i], ring[i + 1]) && twoSided(ring[i], ring[i + 1], a, b)) return true;
        }
    }
    return false;
}

} // namespace

SymbolClip::SymbolClip(std::vector<std::string> layerIDs_, const Geometry<double>& area)
    : layerIDs(std::make_move_iterator(layerIDs_.begin()), std::make_move_iterator(layerIDs_.end())) {
    const auto add = [&](const Polygon<double>& polygon) {
        if (!polygon.empty()) polygons.push_back(clipPolygon(polygon));
    };
    if (area.is<Polygon<double>>()) {
        add(area.get<Polygon<double>>());
    } else if (area.is<MultiPolygon<double>>()) {
        std::ranges::for_each(area.get<MultiPolygon<double>>(), add);
    }
}

bool SymbolClip::holds(const ClipPolygon& polygon, const std::vector<Point<double>>& points) {
    if (!std::ranges::all_of(points, [&](const auto& p) { return contains(polygon, p); })) return false;
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        if (crosses(polygon, points[i], points[i + 1])) return false;
    }
    return true;
}

SymbolClip::Tester SymbolClip::tester(const std::vector<std::string>& bucketLayerIDs,
                                      const CanonicalTileID& tile) const {
    if (std::ranges::none_of(bucketLayerIDs, [&](const auto& id) { return layerIDs.contains(id); })) return {};
    const double size = 1.0 / static_cast<double>(1u << tile.z);
    const double x0 = tile.x * size;
    const double y0 = tile.y * size;
    std::vector<ClipPolygon> near;
    for (const auto& p : polygons) {
        if (p.minX <= x0 + size && p.maxX >= x0 && p.minY <= y0 + size && p.maxY >= y0) near.push_back(p);
    }
    if (near.empty()) return {};
    const double unit = size / util::EXTENT;
    return [near = std::move(near), x0, y0, unit](const std::vector<Point<double>>& points) {
        std::vector<Point<double>> world;
        world.reserve(points.size());
        for (const auto& p : points) world.emplace_back(x0 + p.x * unit, y0 + p.y * unit);
        return std::ranges::any_of(near, [&](const ClipPolygon& polygon) { return holds(polygon, world); });
    };
}

} // namespace mln
