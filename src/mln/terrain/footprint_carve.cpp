#include <mln/terrain/footprint_carve.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace mln {
namespace terrain {

namespace {

constexpr double inf = std::numeric_limits<double>::infinity();

double maxOf(const Sides& sides) {
    return std::max(sides[0], sides[1]);
}

/// Whether a point lies past either end of a footprint, which are cut square; only the joins between its pieces
/// are rounded
bool beyondEnds(const Footprint& f, double x, double y) {
    const auto past = [&](const Point& a, const Point& b) {
        return (x - a[0]) * (a[0] - b[0]) + (y - a[1]) * (a[1] - b[1]) > 0;
    };
    const auto& p = f.points;
    return past(p[0], p[1]) || past(p[p.size() - 1], p[p.size() - 2]);
}

/// The height `off` metres to one `side` of a footprint, `t` of the way along its piece `i`
double heightAt(const Footprint& f, size_t i, double t, double off, size_t side) {
    const auto along = [&](const std::vector<double>& h) {
        return h[i] + (h[i + 1] - h[i]) * t;
    };
    if (off <= f.inner[side]) {
        return along(f.floor);
    }
    return along(f.top[side]) + std::max(0.0, off - f.shoulder[side]) * cutBank * (f.fill ? -1 : 1);
}

} // namespace

Footprint footprint(std::vector<Point> points,
                    std::vector<double> floor,
                    std::array<std::vector<double>, 2> top,
                    Sides inner,
                    Sides shoulder,
                    Sides outer,
                    bool fill) {
    const Bounds bounds = boundsOf(points, maxOf(outer));
    return {.points = std::move(points),
            .floor = std::move(floor),
            .top = std::move(top),
            .inner = inner,
            .shoulder = shoulder,
            .outer = outer,
            .fill = fill,
            .bounds = bounds};
}

std::optional<double> carvedAt(const Footprint& f, const Point& point) {
    const auto [x, y] = point;
    if (beyondEnds(f, x, y)) {
        return std::nullopt;
    }
    const double scale = metresPerUnit(y);
    double best = inf;
    std::optional<double> height;
    for (size_t i = 0; i + 1 < f.points.size(); i++) {
        const Point& a = f.points[i];
        const Point& b = f.points[i + 1];
        const double ex = b[0] - a[0];
        const double ey = b[1] - a[1];
        const double length = std::hypot(ex, ey);
        if (length == 0) {
            continue;
        }
        const double t = std::max(0.0, std::min(1.0, ((x - a[0]) * ex + (y - a[1]) * ey) / (length * length)));
        const double dx = x - a[0] - ex * t;
        const double dy = y - a[1] - ey * t;
        const size_t side = dx * -ey + dy * ex >= 0 ? 0 : 1;
        const double off = std::hypot(dx, dy) * scale;
        if (off > f.outer[side] || off >= best) {
            continue;
        }
        best = off;
        height = heightAt(f, i, t, off, side);
    }
    return height;
}

bool carveTile(Elevation& tile, const CanonicalTileID& id, std::span<const Footprint> footprints) {
    const double n = std::exp2(id.z);
    const int32_t dim = tile.dim();
    const int32_t border = tile.border();
    const auto clamp = [&](double v) {
        return static_cast<int32_t>(std::max<double>(-border, std::min<double>(dim + border - 1, v)));
    };
    bool changed = false;
    for (const Footprint& f : footprints) {
        // Work in the tile's pixels: the footprint's line moved into them, and its reach in pixels
        std::vector<Point> pts;
        pts.reserve(f.points.size());
        double minX = inf, minY = inf, maxX = -inf, maxY = -inf;
        for (const auto& [x, y] : f.points) {
            const Point p{(x * n - id.x) * dim, (y * n - id.y) * dim};
            pts.push_back(p);
            minX = std::min(minX, p[0]);
            maxX = std::max(maxX, p[0]);
            minY = std::min(minY, p[1]);
            maxY = std::max(maxY, p[1]);
        }
        const double metres = metresPerUnit(f.points[0][1]) / (n * dim);
        const double reach = maxOf(f.outer) / metres;
        const int32_t x0 = clamp(std::floor(minX - reach));
        const int32_t x1 = clamp(std::ceil(maxX + reach));
        const int32_t y0 = clamp(std::floor(minY - reach));
        const int32_t y1 = clamp(std::ceil(maxY + reach));
        if (x0 > x1 || y0 > y1 || maxX + reach < -border || minX - reach > dim + border || maxY + reach < -border ||
            minY - reach > dim + border) {
            continue;
        }
        const int32_t w = x1 - x0 + 1;
        // Single precision, as the web keeps them
        std::vector<float> best(static_cast<size_t>(w) * (y1 - y0 + 1), std::numeric_limits<float>::infinity());
        std::vector<float> height(best.size());
        const Point& s0 = pts[0];
        const Point& s1 = pts[1];
        const Point& e0 = pts[pts.size() - 1];
        const Point& e1 = pts[pts.size() - 2];
        for (size_t i = 0; i + 1 < pts.size(); i++) {
            const auto [ax, ay] = pts[i];
            const double ex = pts[i + 1][0] - ax;
            const double ey = pts[i + 1][1] - ay;
            const double length2 = ex * ex + ey * ey;
            if (length2 == 0) {
                continue;
            }
            const int32_t ya = clamp(std::floor(std::min(ay, ay + ey) - reach));
            const int32_t yb = clamp(std::ceil(std::max(ay, ay + ey) + reach));
            const int32_t xa = clamp(std::floor(std::min(ax, ax + ex) - reach));
            const int32_t xb = clamp(std::ceil(std::max(ax, ax + ex) + reach));
            for (int32_t y = ya; y <= yb; y++) {
                for (int32_t x = xa; x <= xb; x++) {
                    if ((x - s0[0]) * (s0[0] - s1[0]) + (y - s0[1]) * (s0[1] - s1[1]) > 0) continue;
                    if ((x - e0[0]) * (e0[0] - e1[0]) + (y - e0[1]) * (e0[1] - e1[1]) > 0) continue;
                    double t = ((x - ax) * ex + (y - ay) * ey) / length2;
                    t = t < 0 ? 0 : t > 1 ? 1 : t;
                    const double dx = x - ax - ex * t;
                    const double dy = y - ay - ey * t;
                    const double off = std::sqrt(dx * dx + dy * dy) * metres;
                    const size_t k = static_cast<size_t>(y - y0) * w + (x - x0);
                    if (off >= best[k]) continue;
                    const size_t side = dx * -ey + dy * ex >= 0 ? 0 : 1;
                    if (off > f.outer[side]) continue;
                    best[k] = static_cast<float>(off);
                    height[k] = static_cast<float>(heightAt(f, i, t, off, side));
                }
            }
        }
        for (int32_t y = y0; y <= y1; y++) {
            for (int32_t x = x0; x <= x1; x++) {
                const size_t k = static_cast<size_t>(y - y0) * w + (x - x0);
                if (std::isinf(best[k])) continue;
                const double ground = tile.get(x, y);
                if (f.fill ? height[k] <= ground : height[k] >= ground) continue;
                tile.set(x, y, height[k]);
                changed = true;
            }
        }
    }
    return changed;
}

namespace {

class CutCarving final : public Carving {
public:
    explicit CutCarving(Footprint f_)
        : Carving(f_.bounds),
          f(std::move(f_)) {}

    bool carve(Elevation& tile, const CanonicalTileID& id) const override {
        return carveTile(tile, id, std::span<const Footprint>(&f, 1));
    }

private:
    const Footprint f;
};

} // namespace

CarvingPtr cutCarving(Footprint f) {
    return std::make_shared<const CutCarving>(std::move(f));
}

} // namespace terrain
} // namespace mln
