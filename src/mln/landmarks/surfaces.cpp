#include <mln/landmarks/landmarks.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace mln {
namespace landmarks {

namespace {

constexpr double cellMetres = 4;
constexpr double maxCells = 128;
constexpr double upward = 0.5;
constexpr double edgeReach = 6;
constexpr std::array<double, 4> reachSteps{1.5, 3, 4.5, edgeReach};

std::optional<double> heightOver(const StandingSurface& s, double x, double z) {
    const auto i = static_cast<int>(std::floor((x - s.minX) / s.cell));
    const auto j = static_cast<int>(std::floor((z - s.minZ) / s.cell));
    if (i < 0 || j < 0 || i >= s.cols || j >= s.rows) return std::nullopt;
    std::optional<double> best;
    for (const auto t : s.cells[j * s.cols + i]) {
        const float* o = s.triangles.data() + t * 9;
        const double ax = o[0], ay = o[1], az = o[2], bx = o[3], by = o[4], bz = o[5], cx = o[6], cy = o[7], cz = o[8];
        const double d = (bz - cz) * (ax - cx) + (cx - bx) * (az - cz);
        if (std::abs(d) < 1e-9) continue;
        const double wa = ((bz - cz) * (x - cx) + (cx - bx) * (z - cz)) / d;
        const double wb = ((cz - az) * (x - cx) + (ax - cx) * (z - cz)) / d;
        const double wc = 1 - wa - wb;
        constexpr double e = -1e-6;
        if (wa < e || wb < e || wc < e) continue;
        const double y = wa * ay + wb * by + wc * cy;
        if (!best || y > *best) best = y;
    }
    return best;
}

} // namespace

std::optional<StandingSurface> standingSurface(const std::vector<objects::GlbPrimitive>& primitives) {
    std::vector<float> corners;
    for (const auto& p : primitives) {
        if (p.node != -1 || !isStandable(p.material)) continue;
        const auto& v = p.position;
        for (std::size_t t = 0; t + 2 < p.index.size(); t += 3) {
            const std::size_t a = p.index[t] * 3, b = p.index[t + 1] * 3, c = p.index[t + 2] * 3;
            const double ux = v[b] - v[a], uy = v[b + 1] - v[a + 1], uz = v[b + 2] - v[a + 2];
            const double wx = v[c] - v[a], wy = v[c + 1] - v[a + 1], wz = v[c + 2] - v[a + 2];
            const double nx = uy * wz - uz * wy, ny = uz * wx - ux * wz, nz = ux * wy - uy * wx;
            const double length = std::hypot(nx, ny, nz);
            if (!(length > 0) || std::abs(ny) / length < upward) continue;
            for (const auto k : {a, b, c}) corners.insert(corners.end(), {v[k], v[k + 1], v[k + 2]});
        }
    }
    if (corners.empty()) return std::nullopt;
    StandingSurface s;
    s.triangles = std::move(corners);
    double minX = std::numeric_limits<double>::infinity(), minZ = minX, maxX = -minX, maxZ = -minX;
    for (std::size_t i = 0; i < s.triangles.size(); i += 3) {
        minX = std::min<double>(minX, s.triangles[i]);
        maxX = std::max<double>(maxX, s.triangles[i]);
        minZ = std::min<double>(minZ, s.triangles[i + 2]);
        maxZ = std::max<double>(maxZ, s.triangles[i + 2]);
    }
    s.minX = minX;
    s.minZ = minZ;
    s.cell = std::max({cellMetres, (maxX - minX) / maxCells, (maxZ - minZ) / maxCells});
    s.cols = std::max(1, static_cast<int>(std::ceil((maxX - minX) / s.cell)));
    s.rows = std::max(1, static_cast<int>(std::ceil((maxZ - minZ) / s.cell)));
    s.cells.resize(static_cast<std::size_t>(s.cols) * s.rows);
    const auto col = [&](double x) {
        return std::min(s.cols - 1, std::max(0, static_cast<int>(std::floor((x - minX) / s.cell))));
    };
    const auto row = [&](double z) {
        return std::min(s.rows - 1, std::max(0, static_cast<int>(std::floor((z - minZ) / s.cell))));
    };
    for (std::size_t t = 0; t < s.triangles.size() / 9; t++) {
        const float* o = s.triangles.data() + t * 9;
        for (int j = row(std::min({o[2], o[5], o[8]})); j <= row(std::max({o[2], o[5], o[8]})); j++) {
            for (int i = col(std::min({o[0], o[3], o[6]})); i <= col(std::max({o[0], o[3], o[6]})); i++) {
                s.cells[j * s.cols + i].push_back(static_cast<uint32_t>(t));
            }
        }
    }
    return s;
}

std::optional<double> surfaceHeight(const StandingSurface& s, double x, double z) {
    if (const auto on = heightOver(s, x, z)) return on;
    if (x < s.minX - edgeReach || z < s.minZ - edgeReach || x > s.minX + s.cols * s.cell + edgeReach ||
        z > s.minZ + s.rows * s.cell + edgeReach) {
        return std::nullopt;
    }
    for (const double r : reachSteps) {
        std::optional<double> best;
        for (int k = 0; k < 8; k++) {
            const double angle = k * std::numbers::pi / 4;
            const auto y = heightOver(s, x + std::cos(angle) * r, z + std::sin(angle) * r);
            if (y && (!best || *y > *best)) best = y;
        }
        if (best) return best;
    }
    return std::nullopt;
}

std::optional<double> GroundSurfaces::standOn(double lng, double lat) const {
    std::optional<double> best;
    for (const auto& entry : entries) {
        const auto [x, z] = lngLatToModel(entry.landmark, lng, lat);
        const auto y = surfaceHeight(*entry.surface, x, z);
        if (!y) continue;
        const double h = entry.origin + *y * entry.landmark.scale;
        if (!best || h > *best) best = h;
    }
    return best;
}

} // namespace landmarks
} // namespace mln
