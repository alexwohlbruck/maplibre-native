#include <mln/landmarks/landmarks.hpp>

#include <algorithm>
#include <cmath>

namespace mln {
namespace landmarks {

namespace {
/// The finest cell, in model metres, and the most cells along either side.
constexpr double cellMetres = 1.5;
constexpr double maxCells = 256;
} // namespace

Coverage planCoverage(const objects::GlbModel& model, const std::map<int, std::array<float, 16>>* pose) {
    const Footprint bounds{model.min[0], model.max[0], model.min[2], model.max[2]};
    const double spanX = std::max(bounds.maxX - bounds.minX, 0.0);
    const double spanZ = std::max(bounds.maxZ - bounds.minZ, 0.0);
    const double cell = std::max({cellMetres, spanX / maxCells, spanZ / maxCells});
    const int cols = std::max(1, static_cast<int>(std::ceil(spanX / cell)));
    const int rows = std::max(1, static_cast<int>(std::ceil(spanZ / cell)));
    std::vector<uint8_t> covered(static_cast<std::size_t>(cols) * rows);

    const auto col = [&](double x) {
        return std::min(cols - 1, std::max(0, static_cast<int>(std::floor((x - bounds.minX) / cell))));
    };
    const auto row = [&](double z) {
        return std::min(rows - 1, std::max(0, static_cast<int>(std::floor((z - bounds.minZ) / cell))));
    };
    const auto mark = [&](double x, double z) {
        covered[row(z) * cols + col(x)] = 1;
    };
    const auto edge = [&](double ax, double az, double bx, double bz) {
        const auto steps = static_cast<int>(std::ceil(std::hypot(bx - ax, bz - az) / (cell / 2)));
        const double d = steps ? steps : 1;
        for (int s = 0; s <= steps; s++) mark(ax + ((bx - ax) * s) / d, az + ((bz - az) * s) / d);
    };

    for (const auto& p : model.primitives) {
        const std::array<float, 16>* m = nullptr;
        if (p.node >= 0 && pose) {
            if (const auto it = pose->find(p.node); it != pose->end()) m = &it->second;
        }
        const std::size_t n = p.position.size() / 3;
        // Float32, as the web's scratch arrays are.
        std::vector<float> xs(n), zs(n);
        for (std::size_t v = 0; v < n; v++) {
            const double x = p.position[v * 3], y = p.position[v * 3 + 1], z = p.position[v * 3 + 2];
            xs[v] = static_cast<float>(m ? (*m)[0] * x + (*m)[4] * y + (*m)[8] * z + (*m)[12] : x);
            zs[v] = static_cast<float>(m ? (*m)[2] * x + (*m)[6] * y + (*m)[10] * z + (*m)[14] : z);
        }
        for (std::size_t t = 0; t + 2 < p.index.size(); t += 3) {
            const auto a = p.index[t], b = p.index[t + 1], c = p.index[t + 2];
            const double xa = xs[a], za = zs[a], xb = xs[b], zb = zs[b], xc = xs[c], zc = zs[c];
            edge(xa, za, xb, zb);
            edge(xb, zb, xc, zc);
            edge(xc, zc, xa, za);
            const double area = (xb - xa) * (zc - za) - (zb - za) * (xc - xa);
            if (std::abs(area) < cell * cell) continue;
            const int i0 = col(std::min({xa, xb, xc})), i1 = col(std::max({xa, xb, xc}));
            const int j0 = row(std::min({za, zb, zc})), j1 = row(std::max({za, zb, zc}));
            for (int j = j0; j <= j1; j++) {
                for (int i = i0; i <= i1; i++) {
                    const double x = bounds.minX + (i + 0.5) * cell;
                    const double z = bounds.minZ + (j + 0.5) * cell;
                    const double e0 = (xb - xa) * (z - za) - (zb - za) * (x - xa);
                    const double e1 = (xc - xb) * (z - zb) - (zc - zb) * (x - xb);
                    const double e2 = (xa - xc) * (z - zc) - (za - zc) * (x - xc);
                    if (area > 0 ? e0 >= 0 && e1 >= 0 && e2 >= 0 : e0 <= 0 && e1 <= 0 && e2 <= 0) {
                        covered[j * cols + i] = 1;
                    }
                }
            }
        }
    }

    std::vector<int32_t> sums(static_cast<std::size_t>(cols + 1) * (rows + 1));
    for (int j = 0; j < rows; j++) {
        for (int i = 0; i < cols; i++) {
            sums[(j + 1) * (cols + 1) + i + 1] = covered[j * cols + i] + sums[j * (cols + 1) + i + 1] +
                                                 sums[(j + 1) * (cols + 1) + i] - sums[j * (cols + 1) + i];
        }
    }
    return {bounds, cell, cols, rows, std::move(sums)};
}

bool coveredNear(const Coverage& coverage, double x, double z, double tol) {
    const auto& b = coverage.bounds;
    if (x < b.minX - tol || x > b.maxX + tol || z < b.minZ - tol || z > b.maxZ + tol) return false;
    const int i0 = std::max(0, static_cast<int>(std::floor((x - tol - b.minX) / coverage.cell)));
    const int i1 = std::min(coverage.cols - 1, static_cast<int>(std::floor((x + tol - b.minX) / coverage.cell)));
    const int j0 = std::max(0, static_cast<int>(std::floor((z - tol - b.minZ) / coverage.cell)));
    const int j1 = std::min(coverage.rows - 1, static_cast<int>(std::floor((z + tol - b.minZ) / coverage.cell)));
    if (i0 > i1 || j0 > j1) return false;
    const int w = coverage.cols + 1;
    const auto& s = coverage.sums;
    return s[(j1 + 1) * w + i1 + 1] - s[j0 * w + i1 + 1] - s[(j1 + 1) * w + i0] + s[j0 * w + i0] > 0;
}

} // namespace landmarks
} // namespace mln
