#include <mln/terrain/carving.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace mln {
namespace terrain {

namespace {
constexpr double world = 40075016.686;
} // namespace

double metresPerUnit(double y) {
    const double lat = std::atan(std::sinh(std::numbers::pi * (1 - 2 * y)));
    return world * std::cos(lat);
}

Bounds boundsOf(const std::vector<Point>& points, double metres) {
    const double pad = metres != 0 && !points.empty() ? metres / metresPerUnit(points[0][1]) : 0;
    constexpr double inf = std::numeric_limits<double>::infinity();
    Bounds b{.minX = inf, .minY = inf, .maxX = -inf, .maxY = -inf};
    for (const auto& [x, y] : points) {
        b = {.minX = std::min(b.minX, x),
             .minY = std::min(b.minY, y),
             .maxX = std::max(b.maxX, x),
             .maxY = std::max(b.maxY, y)};
    }
    return {.minX = b.minX - pad, .minY = b.minY - pad, .maxX = b.maxX + pad, .maxY = b.maxY + pad};
}

Bounds tileBounds(const CanonicalTileID& id) {
    const double n = std::exp2(id.z);
    return {.minX = id.x / n, .minY = id.y / n, .maxX = (id.x + 1) / n, .maxY = (id.y + 1) / n};
}

bool tileUnder(const CanonicalTileID& id, const std::vector<Bounds>& areas) {
    const Bounds tile = tileBounds(id);
    return std::ranges::any_of(areas, [&](const Bounds& a) { return tile.meets(a); });
}

} // namespace terrain
} // namespace mln
