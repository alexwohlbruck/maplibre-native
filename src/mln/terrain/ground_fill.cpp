#include <mln/terrain/ground_fill.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace mln {
namespace terrain {

namespace {

/// Ring samples the first guess is interpolated from
constexpr size_t guessSamples = 128;
/// Relaxation sweeps toward the smooth surface, and their over-relaxation
constexpr int sweeps = 60;
constexpr double omega = 1.8;

constexpr float nan = std::numeric_limits<float>::quiet_NaN();

bool coveredCell(const Coverage& c, int32_t i, int32_t j) {
    const int32_t w = c.cols + 1;
    return c.sums[(j + 1) * w + i + 1] - c.sums[j * w + i + 1] - c.sums[(j + 1) * w + i] + c.sums[j * w + i] > 0;
}

/// Cells within `r` of a set one, square
std::vector<uint8_t> dilate(const std::vector<uint8_t>& cells, int32_t cols, int32_t rows, int32_t r) {
    std::vector<uint8_t> across(cells.size());
    for (int32_t j = 0; j < rows; j++) {
        for (int32_t i = 0; i < cols; i++) {
            if (!cells[j * cols + i]) continue;
            for (int32_t x = std::max(0, i - r); x <= std::min(cols - 1, i + r); x++) across[j * cols + x] = 1;
        }
    }
    std::vector<uint8_t> out(cells.size());
    for (int32_t j = 0; j < rows; j++) {
        for (int32_t i = 0; i < cols; i++) {
            if (!across[j * cols + i]) continue;
            for (int32_t y = std::max(0, j - r); y <= std::min(rows - 1, j + r); y++) out[y * cols + i] = 1;
        }
    }
    return out;
}

/// The affine taking `o + i u + j v` back to (i, j)
std::array<double, 6> invert(const Point& o, const Point& u, const Point& v) {
    const double det = u[0] * v[1] - u[1] * v[0];
    const double a = v[1] / det;
    const double b = -v[0] / det;
    const double d = -u[1] / det;
    const double e = u[0] / det;
    return {a, b, -(a * o[0] + b * o[1]), d, e, -(d * o[0] + e * o[1])};
}

/// Least squares h = c0 + c1 i + c2 j; level at the mean where the ring has no spread to tilt by
std::array<double, 3> fitPlane(const std::vector<std::array<double, 3>>& pts) {
    const auto n = static_cast<double>(pts.size());
    std::array<double, 3> mean{0, 0, 0};
    for (size_t c = 0; c < 3; c++) {
        double s = 0;
        for (const auto& p : pts) s += p[c];
        mean[c] = s / n;
    }
    const auto [mi, mj, mh] = mean;
    double sii = 0, sij = 0, sjj = 0, sih = 0, sjh = 0;
    for (const auto& [i, j, h] : pts) {
        const double di = i - mi, dj = j - mj, dh = h - mh;
        sii += di * di;
        sij += di * dj;
        sjj += dj * dj;
        sih += di * dh;
        sjh += dj * dh;
    }
    const double det = sii * sjj - sij * sij;
    if (std::abs(det) < 1e-9 * std::max(1.0, sii * sjj)) return {mh, 0, 0};
    const double c1 = (sih * sjj - sjh * sij) / det;
    const double c2 = (sjh * sii - sih * sij) / det;
    return {mh - c1 * mi - c2 * mj, c1, c2};
}

/// A first surface inside: the plane through the ring, which keeps the site's slope, plus the ring's departures from
/// it, inverse-distance weighted. Relaxing from here only has to settle the detail.
void guess(std::vector<float>& heights,
           const std::vector<uint8_t>& inside,
           int32_t cols,
           const std::vector<int32_t>& ring) {
    const double step = std::max(1.0, static_cast<double>(ring.size()) / guessSamples);
    const size_t count = std::min(ring.size(), guessSamples);
    std::vector<std::array<double, 3>> pts(count);
    for (size_t n = 0; n < count; n++) {
        const int32_t k = ring[static_cast<size_t>(std::floor(n * step))];
        pts[n] = {static_cast<double>(k % cols), std::floor(static_cast<double>(k) / cols), heights[k]};
    }
    const auto plane = fitPlane(pts);
    const auto level = [&](double i, double j) {
        return plane[0] + plane[1] * i + plane[2] * j;
    };
    std::vector<double> off(count);
    for (size_t n = 0; n < count; n++) off[n] = pts[n][2] - level(pts[n][0], pts[n][1]);
    for (size_t k = 0; k < inside.size(); k++) {
        if (!inside[k]) continue;
        const double i = static_cast<double>(k % cols);
        const double j = std::floor(static_cast<double>(k) / cols);
        double sum = 0;
        double weights = 0;
        for (size_t n = 0; n < count; n++) {
            const double w = 1 / ((pts[n][0] - i) * (pts[n][0] - i) + (pts[n][1] - j) * (pts[n][1] - j));
            sum += w * off[n];
            weights += w;
        }
        heights[k] = static_cast<float>(level(i, j) + sum / weights);
    }
}

/// One sweep of over-relaxed Gauss-Seidel toward each inside cell being its neighbours' mean, the ring held fixed
void relax(std::vector<float>& heights, const std::vector<uint8_t>& inside, int32_t cols, int32_t rows) {
    for (int32_t j = 1; j < rows - 1; j++) {
        for (int32_t i = 1; i < cols - 1; i++) {
            const int32_t k = j * cols + i;
            if (!inside[k]) continue;
            double sum = 0;
            int count = 0;
            for (const int32_t neighbour : {k - 1, k + 1, k - cols, k + cols}) {
                const float h = heights[neighbour];
                if (!std::isnan(h)) {
                    sum += h;
                    count++;
                }
            }
            if (count) heights[k] = static_cast<float>(heights[k] + omega * (sum / count - heights[k]));
        }
    }
}

std::optional<double> filledHeight(const GroundFill& fill, double u, double v) {
    const auto i = static_cast<int64_t>(std::floor(u));
    const auto j = static_cast<int64_t>(std::floor(v));
    if (i < 0 || j < 0 || i >= fill.cols || j >= fill.rows || !fill.inside[j * fill.cols + i]) return std::nullopt;
    // Between cell centres; every neighbour of an inside cell is inside or on the ring
    const double fu = u - 0.5;
    const double fv = v - 0.5;
    const double i0 = std::floor(fu);
    const double j0 = std::floor(fv);
    const double tx = fu - i0;
    const double ty = fv - j0;
    double sum = 0;
    double weights = 0;
    const std::array<std::array<double, 3>, 4> corners{
        {{0, 0, (1 - tx) * (1 - ty)}, {1, 0, tx * (1 - ty)}, {0, 1, (1 - tx) * ty}, {1, 1, tx * ty}}};
    for (const auto& [di, dj, w] : corners) {
        const double a = i0 + di;
        const double c = j0 + dj;
        if (a < 0 || c < 0 || a >= fill.cols || c >= fill.rows || w == 0) continue;
        const float h = fill.heights[static_cast<size_t>(c) * fill.cols + static_cast<size_t>(a)];
        if (!std::isnan(h)) {
            sum += w * h;
            weights += w;
        }
    }
    return weights != 0 ? sum / weights : fill.heights[j * fill.cols + i];
}

class FillCarving final : public Carving {
public:
    explicit FillCarving(GroundFill fill_)
        : Carving(fill_.bounds),
          fill(std::move(fill_)) {}

    bool carve(Elevation& tile, const CanonicalTileID& id) const override { return fillTile(tile, id, fill); }

private:
    const GroundFill fill;
};

} // namespace

std::optional<GroundFill> groundFill(const Coverage& coverage,
                                     const std::function<Point(double x, double z)>& toMap,
                                     double metres,
                                     const BareGround& bare) {
    const auto grow = std::max<int32_t>(1,
                                        static_cast<int32_t>(std::ceil(fillMarginMetres / (coverage.cell * metres))));
    // Room round the coverage for the margin and the ring
    const int32_t pad = grow + 1;
    const int32_t cols = coverage.cols + 2 * pad;
    const int32_t rows = coverage.rows + 2 * pad;
    std::vector<uint8_t> covered(static_cast<size_t>(cols) * rows);
    for (int32_t j = 0; j < coverage.rows; j++) {
        for (int32_t i = 0; i < coverage.cols; i++) {
            if (coveredCell(coverage, i, j)) covered[(j + pad) * cols + i + pad] = 1;
        }
    }
    auto inside = dilate(covered, cols, rows, grow);
    const auto near = dilate(inside, cols, rows, 1);

    // Grid units on the map: cell (i, j) spans [i, i + 1] x [j, j + 1] from the padded grid's corner
    const auto plan = [&](double i, double j) {
        return toMap(coverage.minX + (i - pad) * coverage.cell, coverage.minZ + (j - pad) * coverage.cell);
    };
    const Point o = plan(0, 0);
    const Point ex = plan(1, 0);
    const Point ez = plan(0, 1);
    const auto toCell = invert(o, {ex[0] - o[0], ex[1] - o[1]}, {ez[0] - o[0], ez[1] - o[1]});
    const auto point = [&](double i, double j) -> Point {
        return {o[0] + (ex[0] - o[0]) * i + (ez[0] - o[0]) * j, o[1] + (ex[1] - o[1]) * i + (ez[1] - o[1]) * j};
    };

    std::vector<float> heights(static_cast<size_t>(cols) * rows, nan);
    std::vector<int32_t> ring;
    bool any = false;
    for (int32_t k = 0; std::cmp_less(k, near.size()); k++) {
        if (inside[k]) {
            any = true;
            continue;
        }
        if (!near[k]) continue;
        const auto h = bare(point((k % cols) + 0.5, std::floor(static_cast<double>(k) / cols) + 0.5));
        if (!h) return std::nullopt;
        heights[k] = static_cast<float>(*h);
        if (std::isfinite(*h)) ring.push_back(k);
    }
    if (!any || ring.empty()) return std::nullopt;

    guess(heights, inside, cols, ring);
    for (int sweep = 0; sweep < sweeps; sweep++) relax(heights, inside, cols, rows);

    constexpr double inf = std::numeric_limits<double>::infinity();
    Bounds bounds{.minX = inf, .minY = inf, .maxX = -inf, .maxY = -inf};
    const auto c = static_cast<double>(cols);
    const auto r = static_cast<double>(rows);
    for (const auto& [i, j] : std::array<std::array<double, 2>, 4>{{{0, 0}, {c, 0}, {0, r}, {c, r}}}) {
        const auto [x, y] = point(i, j);
        bounds = {.minX = std::min(bounds.minX, x),
                  .minY = std::min(bounds.minY, y),
                  .maxX = std::max(bounds.maxX, x),
                  .maxY = std::max(bounds.maxY, y)};
    }
    return GroundFill{.cols = cols,
                      .rows = rows,
                      .inside = std::move(inside),
                      .heights = std::move(heights),
                      .toCell = toCell,
                      .bounds = bounds};
}

std::optional<double> fillAt(const GroundFill& fill, const Point& p) {
    const auto& t = fill.toCell;
    return filledHeight(fill, t[0] * p[0] + t[1] * p[1] + t[2], t[3] * p[0] + t[4] * p[1] + t[5]);
}

bool fillTile(Elevation& tile, const CanonicalTileID& id, const GroundFill& fill) {
    const double n = std::exp2(id.z);
    const int32_t dim = tile.dim();
    const int32_t border = tile.border();
    const auto& t = fill.toCell;
    const auto& b = fill.bounds;
    // Pixel (x, y) stands at mercator ((tx + x / dim) / n, (ty + y / dim) / n)
    const auto px = [&](double m, double at) {
        return (m * n - at) * dim;
    };
    const auto clamp = [&](double v) {
        return static_cast<int32_t>(std::max<double>(-border, std::min<double>(dim + border - 1, v)));
    };
    const double tx = id.x;
    const double ty = id.y;
    if (px(b.maxX, tx) < -border || px(b.minX, tx) > dim + border || px(b.maxY, ty) < -border ||
        px(b.minY, ty) > dim + border) {
        return false;
    }
    const int32_t x0 = clamp(std::floor(px(b.minX, tx)));
    const int32_t x1 = clamp(std::ceil(px(b.maxX, tx)));
    const int32_t y0 = clamp(std::floor(px(b.minY, ty)));
    const int32_t y1 = clamp(std::ceil(px(b.maxY, ty)));
    bool changed = false;
    for (int32_t y = y0; y <= y1; y++) {
        const double my = (ty + static_cast<double>(y) / dim) / n;
        for (int32_t x = x0; x <= x1; x++) {
            const double mx = (tx + static_cast<double>(x) / dim) / n;
            const auto h = filledHeight(fill, t[0] * mx + t[1] * my + t[2], t[3] * mx + t[4] * my + t[5]);
            if (!h || !(*h < tile.get(x, y))) continue;
            tile.set(x, y, *h);
            changed = true;
        }
    }
    return changed;
}

CarvingPtr fillCarving(GroundFill fill) {
    return std::make_shared<const FillCarving>(std::move(fill));
}

} // namespace terrain
} // namespace mln
