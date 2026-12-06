#include <mln/shading/sun_light.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace mln {
namespace shading {

namespace {

constexpr double earthCircumference = 40075016.686;
/// Metres; the least height the map reaches across the light, for a view narrower than a house.
constexpr double minCoveredHeight = 30;

using Vec3 = std::array<double, 3>;

Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

Vec3 normalized(const Vec3& a) {
    double length = std::hypot(a[0], a[1], a[2]);
    if (length == 0) length = 1;
    return {a[0] / length, a[1] / length, a[2] / length};
}

} // namespace

Mat4 multiply(const Mat4& a, const Mat4& b) {
    Mat4 out{};
    for (int c = 0; c < 4; c++) {
        for (int r = 0; r < 4; r++) {
            out[c * 4 + r] = a[r] * b[c * 4] + a[4 + r] * b[c * 4 + 1] + a[8 + r] * b[c * 4 + 2] +
                             a[12 + r] * b[c * 4 + 3];
        }
    }
    return out;
}

Mat4 tileToMercator(uint8_t z, uint32_t x, uint32_t y, int32_t wrap, double perMetre) {
    const double tiles = std::exp2(z);
    const double s = 1 / (8192 * tiles);
    return {s, 0, 0, 0, 0, s, 0, 0, 0, 0, perMetre, 0, (x + wrap * tiles) / tiles, y / tiles, 0, 1};
}

double perMetreAt(double y) {
    const double latitude = std::atan(std::sinh(std::numbers::pi * (1 - 2 * y)));
    return 1 / (earthCircumference * std::cos(latitude));
}

Region steadyRegion(double x, double y, double half) {
    const double size = std::exp2(std::ceil(std::log2(half) * 2) / 2);
    const double cell = size / 4;
    return {.x = std::round(x / cell) * cell, .y = std::round(y / cell) * cell, .half = size + cell / 2};
}

Mat4 regionQuad(const Region& region) {
    const double side = region.half * 2;
    return {side, 0, 0, 0, 0, side, 0, 0, 0, 0, 1, 0, region.x - region.half, region.y - region.half, 0, 1};
}

Mat4 overheadMatrix(const Region& region) {
    const double s = 1 / region.half;
    return {s, 0, 0, 0, 0, s, 0, 0, 0, 0, 0, 0, -region.x * s, -region.y * s, 0, 1};
}

const Mat4 clipToUV = {0.5, 0, 0, 0, 0, 0.5, 0, 0, 0, 0, 0.5, 0, 0.5, 0.5, 0.5, 1};

double coveredHeight(double span, double ceiling) {
    return std::min(ceiling, std::max(span, minCoveredHeight));
}

SunLight sunLightMatrix(const SunView& view) {
    const auto& region = view.region;
    const double ceiling = view.ceiling;
    const double floor = view.floor;
    const double perMetre = perMetreAt(region.y);
    const Vec3 f = normalized(view.toward);
    const Vec3 r = normalized(std::abs(f[2]) > 0.999 ? Vec3{1, 0, 0} : cross(f, {0, 0, 1}));
    const Vec3 u = cross(r, f);

    const double reach = region.half / perMetre;
    constexpr double inf = std::numeric_limits<double>::infinity();
    Vec3 lo{inf, inf, inf};
    Vec3 hi{-inf, -inf, -inf};
    const double covered = coveredHeight(reach * 2, ceiling);
    // Terrain dips below the floor as well as rising above it.
    for (const double e : {-reach, reach}) {
        for (const double n : {-reach, reach}) {
            for (const double h : {floor - ceiling * 0.25, floor + covered, floor + ceiling}) {
                const Vec3 l{e * r[0] + n * r[1] + h * r[2], e * u[0] + n * u[1] + h * u[2], e * f[0] + n * f[1] + h * f[2]};
                // Across the light only up to the covered height; along it, all the way to the ceiling.
                for (int i = h > floor + covered ? 2 : 0; i < 3; i++) {
                    lo[i] = std::min(lo[i], l[i]);
                    hi[i] = std::max(hi[i], l[i]);
                }
            }
        }
    }
    // Casters just outside the region still throw shadow into it.
    lo[2] -= ceiling;
    const double sx = 2 / (hi[0] - lo[0]);
    const double sy = 2 / (hi[1] - lo[1]);
    const double sz = 2 / (hi[2] - lo[2]);
    // Rows of light-clip ← metric (east, north, up).
    const std::array<std::array<double, 4>, 4> rows = {{
        {r[0] * sx, r[1] * sx, r[2] * sx, -lo[0] * sx - 1},
        {u[0] * sy, u[1] * sy, u[2] * sy, -lo[1] * sy - 1},
        {f[0] * sz, f[1] * sz, f[2] * sz, -lo[2] * sz - 1},
        {0, 0, 0, 1},
    }};
    // Metric ← mercator: east = (x − cx) / pm, north = −(y − cy) / pm, up = z / pm.
    const double k = 1 / perMetre;
    const Mat4 metric = {k, 0, 0, 0, 0, -k, 0, 0, 0, 0, k, 0, -region.x * k, region.y * k, 0, 1};
    Mat4 light{};
    for (int c = 0; c < 4; c++) {
        for (int row = 0; row < 4; row++) {
            light[c * 4 + row] = rows[row][c];
        }
    }
    return {.light = multiply(light, metric),
            .perMetre = perMetre,
            .depthPerMetre = 1 / (hi[2] - lo[2]),
            .texelMetres = std::max(hi[0] - lo[0], hi[1] - lo[1]) / view.size};
}

} // namespace shading
} // namespace mln
