#include <mln/tiles3d/geodesy.hpp>

#include <cmath>
#include <numbers>

namespace mln {
namespace tiles3d {

namespace {

constexpr double pi = std::numbers::pi;
constexpr double a = 6378137.0;
constexpr double f = 1 / 298.257223563;
constexpr double b = a * (1 - f);
constexpr double e2 = f * (2 - f);
constexpr double ep2 = e2 / (1 - e2);
constexpr double circumference = 2 * pi * a;

double rad(double deg) {
    return deg * pi / 180;
}
double deg(double rad) {
    return rad * 180 / pi;
}

} // namespace

Vec3 toEcef(const Geodetic& g) {
    const double lat = rad(g.lat), lng = rad(g.lng);
    const double n = a / std::sqrt(1 - e2 * std::sin(lat) * std::sin(lat));
    return {(n + g.height) * std::cos(lat) * std::cos(lng),
            (n + g.height) * std::cos(lat) * std::sin(lng),
            (n * (1 - e2) + g.height) * std::sin(lat)};
}

// Bowring's method with one refinement, well under a millimetre at the surface.
Geodetic toGeodetic(const Vec3& p) {
    const double x = p[0], y = p[1], z = p[2];
    const double r = std::hypot(x, y);
    if (r < 1e-9) return {0, z >= 0 ? 90.0 : -90.0, std::abs(z) - b};
    double theta = std::atan2(z * a, r * b);
    double lat = std::atan2(z + ep2 * b * std::pow(std::sin(theta), 3), r - e2 * a * std::pow(std::cos(theta), 3));
    theta = std::atan2((1 - f) * std::sin(lat), std::cos(lat));
    lat = std::atan2(z + ep2 * b * std::pow(std::sin(theta), 3), r - e2 * a * std::pow(std::cos(theta), 3));
    const double sinLat = std::sin(lat);
    const double n = a / std::sqrt(1 - e2 * sinLat * sinLat);
    const double height = std::abs(std::cos(lat)) > 1e-10 ? r / std::cos(lat) - n : std::abs(z) - b;
    return {deg(std::atan2(y, x)), deg(lat), height};
}

std::array<double, 2> mercator(double lng, double lat) {
    return {(180 + lng) / 360, (180 - deg(std::log(std::tan(pi / 4 + rad(lat) / 2)))) / 360};
}

std::array<double, 2> lngLatOfMercator(double x, double y) {
    const double y2 = 180 - y * 360;
    return {x * 360 - 180, deg(2 * std::atan(std::exp(rad(y2)))) - 90};
}

double perMetreAt(double lat) {
    return 1 / (circumference * std::cos(rad(lat)));
}

Mat4 identity() {
    return {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
}

Mat4 multiply(const Mat4& m, const Mat4& n) {
    Mat4 out{};
    for (int c = 0; c < 4; c++) {
        for (int r = 0; r < 4; r++) {
            out[c * 4 + r] = m[r] * n[c * 4] + m[4 + r] * n[c * 4 + 1] + m[8 + r] * n[c * 4 + 2] + m[12 + r] * n[c * 4 + 3];
        }
    }
    return out;
}

Vec3 transformPoint(const Mat4& m, const Vec3& p) {
    return {m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12],
            m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13],
            m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14]};
}

Vec3 transformDirection(const Mat4& m, const Vec3& p) {
    return {m[0] * p[0] + m[4] * p[1] + m[8] * p[2],
            m[1] * p[0] + m[5] * p[1] + m[9] * p[2],
            m[2] * p[0] + m[6] * p[1] + m[10] * p[2]};
}

Mat4 yUpToZUp() {
    // (x, y, z) -> (x, -z, y)
    return {1, 0, 0, 0, 0, 0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1};
}

double dot(const Vec3& u, const Vec3& v) {
    return u[0] * v[0] + u[1] * v[1] + u[2] * v[2];
}

double length(const Vec3& v) {
    return std::sqrt(dot(v, v));
}

} // namespace tiles3d
} // namespace mln
