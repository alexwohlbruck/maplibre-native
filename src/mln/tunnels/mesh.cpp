#include <mln/tunnels/mesh.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mln {
namespace tunnels {

std::vector<double> along(const std::vector<Point>& points) {
    std::vector<double> out{0};
    for (std::size_t i = 1; i < points.size(); i++) {
        const auto& [x0, y0] = points[i - 1];
        const auto& [x1, y1] = points[i];
        out.push_back(out[i - 1] + std::hypot(x1 - x0, y1 - y0) * terrain::metresPerUnit((y0 + y1) / 2));
    }
    return out;
}

Point mercator(double lng, double lat) {
    const double s = std::sin(lat * std::numbers::pi / 180);
    return {(lng + 180) / 360, 0.5 - std::log((1 + s) / (1 - s)) / (4 * std::numbers::pi)};
}

std::vector<Edges> outline(const std::vector<Point>& pts, std::array<double, 2> edges, const Point& origin) {
    const std::size_t n = pts.size();
    const double scale = 1 / terrain::metresPerUnit(pts[n / 2][1]);
    const double toLeft = edges[0] * scale;
    const double toRight = edges[1] * scale;
    std::vector<Edges> out;
    out.reserve(n);
    for (std::size_t i = 0; i < n; i++) {
        const auto& p = pts[i];
        const auto& a = pts[i > 0 ? i - 1 : 0];
        const auto& b = pts[std::min(n - 1, i + 1)];
        double tx = b[0] - a[0];
        double ty = b[1] - a[1];
        const double length = std::hypot(tx, ty);
        const double len = length != 0 ? length : 1;
        tx /= len;
        ty /= len;
        double nx = -ty;
        double ny = tx;
        double m = 1;
        if (i > 0 && i < n - 1) {
            const double toP = std::hypot(p[0] - a[0], p[1] - a[1]);
            const double d = toP != 0 ? toP : 1;
            const double ux = (p[0] - a[0]) / d;
            const double uy = (p[1] - a[1]) / d;
            const double dot = nx * -uy + ny * ux;
            m = 1 / std::max(0.5, std::abs(dot));
        }
        nx *= m;
        ny *= m;
        out.push_back({.left = {p[0] + nx * toLeft - origin[0], p[1] + ny * toLeft - origin[1]},
                       .right = {p[0] - nx * toRight - origin[0], p[1] - ny * toRight - origin[1]}});
    }
    return out;
}

namespace {

void vertex(Mesh& out, const Vertex3& p, const Vertex3& n, const Rgb& color) {
    out.position.insert(out.position.end(), p.begin(), p.end());
    out.normal.insert(out.normal.end(), n.begin(), n.end());
    out.color.insert(out.color.end(), color.begin(), color.end());
}

} // namespace

void triangle(Mesh& out, const Vertex3& a, const Vertex3& b, const Vertex3& c, const Rgb& color) {
    const double ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
    const double vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
    const double nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
    const double length = std::hypot(nx, ny, nz);
    const double l = length != 0 ? length : 1;
    const Vertex3 n{nx / l, ny / l, nz / l};
    vertex(out, a, n, color);
    vertex(out, b, n, color);
    vertex(out, c, n, color);
}

void quad(Mesh& out, const Vertex3& a, const Vertex3& b, const Vertex3& c, const Vertex3& d, const Rgb& color) {
    triangle(out, a, b, c, color);
    triangle(out, a, c, d, color);
}

} // namespace tunnels
} // namespace mln
