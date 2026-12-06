#include <mln/terrain/pad.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace mln {
namespace terrain {

namespace {

/// How steeply the ground banks back from a pad, in metres per metre: gently, so streets crossing it read as graded
constexpr double bank = 0.4;
/// Metres past the flat margin a bank has to meet the ground in
constexpr double bankReach = 60;
/// Pixels past an outline always kept flat, so terrain sampled near its edge never reads the bank
constexpr double edgePixels = 1.5;
/// Metres a pixel past which a tile is too coarse to level: its flat margin would swallow the ground round it
constexpr double coarsestPixel = 8;
/// How far up the ground sampled under a pad its height is taken: low, so a floor sinks a little rather than floats
constexpr double padQuantile = 0.2;
constexpr int sampleGrid = 16;

constexpr double inf = std::numeric_limits<double>::infinity();

double levelled(const Pad& p, double off, double edge, double ground) {
    if (off <= edge) return p.height;
    const double rise = (off - edge) * bank;
    return ground > p.height ? std::min(ground, p.height + rise) : std::max(ground, p.height - rise);
}

/// Distance from a point to a segment, in the units given
double toSegment(const Point& p, const Point& a, const Point& b) {
    const double ex = b[0] - a[0];
    const double ey = b[1] - a[1];
    const double length2 = ex * ex + ey * ey;
    const double t = length2 != 0 ? std::max(0.0, std::min(1.0, ((p[0] - a[0]) * ex + (p[1] - a[1]) * ey) / length2))
                                  : 0;
    return std::hypot(p[0] - a[0] - ex * t, p[1] - a[1] - ey * t);
}

/// Where a row crosses a convex ring, as the span of x inside it
std::optional<std::array<double, 2>> rowSpan(const std::vector<Point>& ring, double y) {
    double lo = inf;
    double hi = -inf;
    for (size_t i = 0; i < ring.size(); i++) {
        const auto [ax, ay] = ring[i];
        const auto [bx, by] = ring[(i + 1) % ring.size()];
        if (ay == by || (ay - y) * (by - y) > 0) continue;
        const double x = ax + ((y - ay) / (by - ay)) * (bx - ax);
        lo = std::min(lo, x);
        hi = std::max(hi, x);
    }
    if (lo <= hi) return std::array<double, 2>{lo, hi};
    return std::nullopt;
}

bool inside(const std::vector<Point>& ring, const Point& p) {
    const auto span = rowSpan(ring, p[1]);
    return span && p[0] >= (*span)[0] && p[0] <= (*span)[1];
}

/// Metres from a point to a pad's outline, 0 within it
double offOutline(const Pad& p, const Point& point) {
    if (inside(p.ring, point)) return 0;
    double best = inf;
    for (size_t i = 0; i < p.ring.size(); i++) {
        best = std::min(best, toSegment(point, p.ring[i], p.ring[(i + 1) % p.ring.size()]));
    }
    return best * metresPerUnit(point[1]);
}

/// Each pixel's distance in pixels to a pad's outline, 0 inside, infinity past its reach, over the window it
/// reaches in the tile
struct Window {
    int32_t x0, y0, x1, y1, w;
    std::vector<float> dist;
};

std::optional<Window> distances(const std::vector<Point>& pts, double reach, int32_t dim, int32_t border) {
    const auto clamp = [&](double v) {
        return static_cast<int32_t>(std::max<double>(-border, std::min<double>(dim + border - 1, v)));
    };
    double minX = inf, minY = inf, maxX = -inf, maxY = -inf;
    for (const auto& [x, y] : pts) {
        minX = std::min(minX, x);
        maxX = std::max(maxX, x);
        minY = std::min(minY, y);
        maxY = std::max(maxY, y);
    }
    const int32_t x0 = clamp(std::floor(minX - reach));
    const int32_t x1 = clamp(std::ceil(maxX + reach));
    const int32_t y0 = clamp(std::floor(minY - reach));
    const int32_t y1 = clamp(std::ceil(maxY + reach));
    if (maxX + reach < -border || minX - reach > dim + border || maxY + reach < -border ||
        minY - reach > dim + border) {
        return std::nullopt;
    }
    const int32_t w = x1 - x0 + 1;
    std::vector<float> dist(static_cast<size_t>(w) * (y1 - y0 + 1), std::numeric_limits<float>::infinity());
    for (int32_t y = y0; y <= y1; y++) {
        if (const auto span = rowSpan(pts, y)) {
            const auto from = std::max<double>(x0, std::ceil((*span)[0]));
            const auto to = std::min<double>(x1, std::floor((*span)[1]));
            for (auto x = static_cast<int32_t>(from); x <= to; x++) dist[(y - y0) * w + x - x0] = 0;
        }
    }
    for (size_t i = 0; i < pts.size(); i++) {
        const Point& a = pts[i];
        const Point& b = pts[(i + 1) % pts.size()];
        const double ey = b[1] - a[1];
        for (int32_t y = clamp(std::floor(std::min(a[1], b[1]) - reach));
             y <= clamp(std::ceil(std::max(a[1], b[1]) + reach));
             y++) {
            // Only the stretch of the edge within `reach` of this row can be within reach of its pixels
            double t0 = 0;
            double t1 = 1;
            if (ey != 0) {
                t0 = (y - reach - a[1]) / ey;
                t1 = (y + reach - a[1]) / ey;
                if (t0 > t1) std::swap(t0, t1);
            }
            t0 = std::max(0.0, t0);
            t1 = std::min(1.0, t1);
            if (t0 > t1) continue;
            const double xa = a[0] + (b[0] - a[0]) * t0;
            const double xb = a[0] + (b[0] - a[0]) * t1;
            for (int32_t x = clamp(std::floor(std::min(xa, xb) - reach));
                 x <= clamp(std::ceil(std::max(xa, xb) + reach));
                 x++) {
                const size_t k = static_cast<size_t>(y - y0) * w + x - x0;
                if (dist[k] == 0) continue;
                const double d = toSegment({static_cast<double>(x), static_cast<double>(y)}, a, b);
                if (d < dist[k]) dist[k] = static_cast<float>(d);
            }
        }
    }
    return Window{.x0 = x0, .y0 = y0, .x1 = x1, .y1 = y1, .w = w, .dist = std::move(dist)};
}

class PadCarving final : public Carving {
public:
    explicit PadCarving(Pad p_)
        : Carving(p_.bounds),
          p(std::move(p_)) {}

    bool carve(Elevation& tile, const CanonicalTileID& id) const override {
        return carvePads(tile, id, std::span<const Pad>(&p, 1));
    }

private:
    const Pad p;
};

} // namespace

Pad pad(std::vector<Point> ring, double height, double edge) {
    const double reach = edge + bankReach;
    const Bounds bounds = boundsOf(ring, reach);
    return {.ring = std::move(ring), .height = height, .edge = edge, .reach = reach, .bounds = bounds};
}

double paddedAt(const Pad& p, const Point& point, double ground) {
    const double off = offOutline(p, point);
    return off > p.reach ? ground : levelled(p, off, p.edge, ground);
}

std::vector<Point> padSamples(const std::vector<Point>& ring) {
    const Bounds b = boundsOf(ring);
    std::vector<Point> points = ring;
    for (int i = 0; i < sampleGrid; i++) {
        for (int j = 0; j < sampleGrid; j++) {
            const Point at{b.minX + ((i + 0.5) / sampleGrid) * (b.maxX - b.minX),
                           b.minY + ((j + 0.5) / sampleGrid) * (b.maxY - b.minY)};
            if (inside(ring, at)) points.push_back(at);
        }
    }
    return points;
}

std::optional<double> padHeight(std::vector<double> samples) {
    std::erase_if(samples, [](double h) { return !std::isfinite(h); });
    if (samples.empty()) return std::nullopt;
    std::ranges::sort(samples);
    return samples[static_cast<size_t>(std::floor((samples.size() - 1) * padQuantile))];
}

bool carvePads(Elevation& tile, const CanonicalTileID& id, std::span<const Pad> pads) {
    const double n = std::exp2(id.z);
    const int32_t dim = tile.dim();
    const int32_t border = tile.border();
    struct Reached {
        const Pad& p;
        double metres;
        double edge;
        Window window;
    };
    std::vector<Reached> reached;
    for (const Pad& p : pads) {
        const double metres = metresPerUnit(p.ring[0][1]) / (n * dim);
        if (metres > coarsestPixel) continue;
        const double edge = std::max(p.edge, edgePixels * metres);
        std::vector<Point> pts;
        pts.reserve(p.ring.size());
        for (const auto& [x, y] : p.ring) pts.push_back({(x * n - id.x) * dim, (y * n - id.y) * dim});
        if (auto window = distances(pts, std::max(p.reach, edge) / metres, dim, border)) {
            reached.push_back({.p = p, .metres = metres, .edge = edge, .window = std::move(*window)});
        }
    }
    bool changed = false;
    for (const bool flat : {false, true}) {
        for (const auto& [p, metres, edge, window] : reached) {
            for (int32_t y = window.y0; y <= window.y1; y++) {
                for (int32_t x = window.x0; x <= window.x1; x++) {
                    const double off = window.dist[static_cast<size_t>(y - window.y0) * window.w + x - window.x0] *
                                       metres;
                    if (off > std::max(p.reach, edge) || (off <= edge) != flat) continue;
                    const double ground = tile.get(x, y);
                    const double height = levelled(p, off, edge, ground);
                    if (std::abs(height - ground) < 0.01) continue;
                    tile.set(x, y, height);
                    changed = true;
                }
            }
        }
    }
    return changed;
}

CarvingPtr padCarving(Pad p) {
    return std::make_shared<const PadCarving>(std::move(p));
}

} // namespace terrain
} // namespace mln
