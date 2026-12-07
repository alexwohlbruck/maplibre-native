#include <mln/renderer/buckets/fill_extrusion_anchor.hpp>

#include <mln/util/constants.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace mln {
namespace fill_extrusion {

namespace {

constexpr double grid = 8.0;

double snapped(double v) {
    return std::max(0.0, std::floor(v / grid) * grid);
}

/// A half extent as the power of two that covers it, in three bits; zero within a grid cell.
double reach(double half) {
    return half <= grid ? 0.0 : std::clamp(std::ceil(std::log2(half / grid)), 1.0, 7.0);
}

struct Cut {
    double span = -1;
    double edge = 0;
    double middle = 0;
};

} // namespace

std::optional<Point<int16_t>> terrainAnchor(const GeometryCollection& polygon, bool center) {
    constexpr double extent = util::EXTENT;
    double west = std::numeric_limits<double>::infinity();
    double north = west;
    double east = -west;
    double south = -west;
    for (const auto& ring : polygon) {
        for (const auto& p : ring) {
            west = std::min(west, static_cast<double>(p.x));
            east = std::max(east, static_cast<double>(p.x));
            north = std::min(north, static_cast<double>(p.y));
            south = std::max(south, static_cast<double>(p.y));
        }
    }
    const double x = (west + east) / 2;
    const double y = (north + south) / 2;
    if (!(east >= west) || x < 0 || x >= extent || y < 0 || y >= extent) return std::nullopt;

    // The widest cut by an edge running north-south, and by one running east-west
    std::array<Cut, 2> cuts;
    for (const auto& [vertical, edge] : {std::pair{true, 0.0}, {true, extent}, {false, 0.0}, {false, extent}}) {
        if (vertical ? !(west < edge && east > edge) : !(north < edge && south > edge)) continue;
        double low = std::numeric_limits<double>::infinity();
        double high = -low;
        for (const auto& ring : polygon) {
            for (std::size_t i = 1; i < ring.size(); ++i) {
                const auto& p = ring[i - 1];
                const auto& q = ring[i];
                const double pa = vertical ? p.x : p.y;
                const double qa = vertical ? q.x : q.y;
                if ((pa < edge) == (qa < edge)) continue;
                const double t = (edge - pa) / (qa - pa);
                const double crossing = vertical ? p.y + (q.y - p.y) * t : p.x + (q.x - p.x) * t;
                low = std::min(low, crossing);
                high = std::max(high, crossing);
            }
        }
        auto& cut = cuts[vertical ? 0 : 1];
        if (high >= low && high - low > cut.span) {
            cut = {.span = high - low, .edge = edge, .middle = (low + high) / 2};
        }
    }

    const auto span = [&](double half) {
        return center ? 0.0 : reach(half);
    };
    const auto point = [](double px, double py) {
        return Point<int16_t>{static_cast<int16_t>(std::floor(px)), static_cast<int16_t>(std::floor(py))};
    };
    const auto& [byColumn, byRow] = cuts;
    if (byColumn.span >= 0 && byRow.span >= 0) return point(byColumn.edge, byRow.edge);
    if (byColumn.span >= 0) return point(byColumn.edge, snapped(byColumn.middle) + span(byColumn.span / 2));
    if (byRow.span >= 0) return point(snapped(byRow.middle) + span(byRow.span / 2), byRow.edge);
    return point(snapped(x) + span((east - west) / 2), snapped(y) + span((south - north) / 2));
}

std::array<float, 2> anchorElevation(int16_t x, int16_t y, const std::function<float(double, double)>& elevationAt) {
    const double px = std::floor(x / grid) * grid;
    const double py = std::floor(y / grid) * grid;
    const double cx = x - px;
    const double cy = y - py;
    const double rx = cx < 0.5 ? 0 : grid * std::exp2(cx);
    const double ry = cy < 0.5 ? 0 : grid * std::exp2(cy);
    float lowest = elevationAt(px, py);
    float highest = lowest;
    if (rx != 0 || ry != 0) {
        for (const auto& [sx, sy] : {std::pair{1.0, 1.0}, {-1.0, -1.0}, {1.0, -1.0}, {-1.0, 1.0}}) {
            const float h = elevationAt(px + sx * rx, py + sy * ry);
            lowest = std::min(lowest, h);
            highest = std::max(highest, h);
        }
    }
    return {lowest, highest};
}

} // namespace fill_extrusion
} // namespace mln
