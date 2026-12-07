#include <mln/decks/deck_geometry.hpp>

#include <mln/terrain/carving.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <numbers>

namespace mln {
namespace decks {

double sideAt(const Chain& chain, int side, std::size_t i, double t) {
    if (!chain.sides) return chain.edges[side];
    const auto& s = (*chain.sides)[side];
    if (t == 0) return s[i];
    return s[i] + (s[std::min(i + 1, s.size() - 1)] - s[i]) * t;
}

double metresPerUnit(double y) {
    return terrain::metresPerUnit(y);
}

Bounds boundsOf(const std::vector<Point>& points, double metres) {
    const auto b = terrain::boundsOf(points, metres);
    return {.minX = b.minX, .minY = b.minY, .maxX = b.maxX, .maxY = b.maxY};
}

namespace {

/// The stretch of a segment inside a box, as parameters along it (Liang-Barsky).
std::optional<std::array<double, 2>> span(const Point& a, const Point& b, const Bounds& box) {
    const double dx = b[0] - a[0];
    const double dy = b[1] - a[1];
    double t0 = 0;
    double t1 = 1;
    const std::array<std::array<double, 2>, 4> edges = {
        {{-dx, a[0] - box.minX}, {dx, box.maxX - a[0]}, {-dy, a[1] - box.minY}, {dy, box.maxY - a[1]}}};
    for (const auto& [p, q] : edges) {
        if (p == 0) {
            if (q < 0) return std::nullopt;
        } else {
            const double r = q / p;
            if (p < 0)
                t0 = std::max(t0, r);
            else
                t1 = std::min(t1, r);
        }
    }
    if (t0 > t1) return std::nullopt;
    return std::array<double, 2>{t0, t1};
}

Point lerp(const Point& a, const Point& b, double t) {
    return {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t};
}

} // namespace

std::vector<std::vector<Point>> clip(const std::vector<Point>& points, const Bounds& box) {
    std::vector<std::vector<Point>> runs;
    std::vector<Point> run;
    const auto flush = [&] {
        if (run.size() >= 2) runs.push_back(std::move(run));
        run.clear();
    };
    for (std::size_t i = 1; i < points.size(); i++) {
        const auto inside = span(points[i - 1], points[i], box);
        if (!inside) {
            flush();
            continue;
        }
        if (run.empty()) run.push_back(lerp(points[i - 1], points[i], (*inside)[0]));
        run.push_back(lerp(points[i - 1], points[i], (*inside)[1]));
        if ((*inside)[1] < 1) flush();
    }
    flush();
    return runs;
}

Beside beside(const std::vector<Point>& points, const Point& q, const std::vector<std::size_t>* segments) {
    Beside best{
        .distance = std::numeric_limits<double>::infinity(), .left = true, .alongside = false, .segment = 1, .t = 0};
    const double scale = metresPerUnit(q[1]);
    const std::size_t count = segments ? segments->size() : (points.empty() ? 0 : points.size() - 1);
    for (std::size_t k = 0; k < count; k++) {
        const std::size_t i = segments ? (*segments)[k] : k + 1;
        const auto& a = points[i - 1];
        const auto& b = points[i];
        const double dx = b[0] - a[0];
        const double dy = b[1] - a[1];
        const double length2 = dx * dx + dy * dy;
        const double raw = ((q[0] - a[0]) * dx + (q[1] - a[1]) * dy) / (length2 != 0 ? length2 : 1);
        const double t = std::clamp(raw, 0.0, 1.0);
        const double distance = std::hypot(a[0] + dx * t - q[0], a[1] + dy * t - q[1]) * scale;
        if (distance < best.distance) {
            const bool alongside = (raw >= 0 || i > 1) && (raw <= 1 || i < points.size() - 1);
            best = {.distance = distance,
                    .left = (q[0] - a[0]) * -dy + (q[1] - a[1]) * dx > 0,
                    .alongside = alongside,
                    .segment = i,
                    .t = t};
        }
    }
    return best;
}

std::vector<double> along(const std::vector<Point>& points) {
    std::vector<double> out{0};
    for (std::size_t i = 1; i < points.size(); i++) {
        const auto& [x0, y0] = points[i - 1];
        const auto& [x1, y1] = points[i];
        out.push_back(out[i - 1] + std::hypot(x1 - x0, y1 - y0) * metresPerUnit((y0 + y1) / 2));
    }
    return out;
}

SegmentIndex segmentIndex(const std::vector<Point>& points) {
    SegmentIndex index{.cell = indexCell / metresPerUnit(points[0][1]), .cells = {}};
    const double cell = index.cell;
    for (std::size_t i = 1; i < points.size(); i++) {
        const auto& a = points[i - 1];
        const auto& b = points[i];
        for (auto x = static_cast<int64_t>(std::floor(std::min(a[0], b[0]) / cell));
             x <= static_cast<int64_t>(std::floor(std::max(a[0], b[0]) / cell));
             x++) {
            for (auto y = static_cast<int64_t>(std::floor(std::min(a[1], b[1]) / cell));
                 y <= static_cast<int64_t>(std::floor(std::max(a[1], b[1]) / cell));
                 y++) {
                index.cells[cellKey(x, y)].push_back(i);
            }
        }
    }
    return index;
}

std::vector<std::size_t> nearSegments(const SegmentIndex& index, const Point& p, double metres) {
    const double r = metres / metresPerUnit(p[1]);
    std::vector<std::size_t> out;
    for (auto x = static_cast<int64_t>(std::floor((p[0] - r) / index.cell));
         x <= static_cast<int64_t>(std::floor((p[0] + r) / index.cell));
         x++) {
        for (auto y = static_cast<int64_t>(std::floor((p[1] - r) / index.cell));
             y <= static_cast<int64_t>(std::floor((p[1] + r) / index.cell));
             y++) {
            if (const auto it = index.cells.find(cellKey(x, y)); it != index.cells.end()) {
                out.insert(out.end(), it->second.begin(), it->second.end());
            }
        }
    }
    return out;
}

std::vector<Point> densify(const std::vector<Point>& points, double step) {
    std::vector<Point> out;
    if (points.empty()) return out;
    out.push_back(points[0]);
    for (std::size_t i = 1; i < points.size(); i++) {
        const auto& a = points[i - 1];
        const auto& b = points[i];
        const double metres = std::hypot(b[0] - a[0], b[1] - a[1]) * metresPerUnit((a[1] + b[1]) / 2);
        const auto n = std::max<int64_t>(1, static_cast<int64_t>(std::ceil(metres / step)));
        for (int64_t k = 1; k <= n; k++) {
            out.push_back({a[0] + ((b[0] - a[0]) * k) / n, a[1] + ((b[1] - a[1]) * k) / n});
        }
    }
    return out;
}

Point mercator(double lng, double lat) {
    const double s = std::sin(lat * std::numbers::pi / 180);
    return {(lng + 180) / 360, 0.5 - std::log((1 + s) / (1 - s)) / (4 * std::numbers::pi)};
}

std::array<double, 2> unmercator(const Point& p) {
    return {p[0] * 360 - 180, std::atan(std::sinh(std::numbers::pi * (1 - 2 * p[1]))) * 180 / std::numbers::pi};
}

std::string jsNumber(double v) {
    if (std::isnan(v)) return "NaN";
    if (std::isinf(v)) return v > 0 ? "Infinity" : "-Infinity";
    if (v == 0) return "0";
    char buffer[40];
    for (int precision = 1; precision <= 17; precision++) {
        std::snprintf(buffer, sizeof buffer, "%.*e", precision - 1, std::abs(v));
        if (std::strtod(buffer, nullptr) == std::abs(v)) break;
    }
    const std::string text(buffer);
    const auto e = text.find('e');
    std::string digits = text.substr(0, 1) + (e > 2 ? text.substr(2, e - 2) : "");
    while (digits.size() > 1 && digits.back() == '0') digits.pop_back();
    const int k = static_cast<int>(digits.size());
    const int n = std::atoi(text.c_str() + e + 1) + 1;
    std::string out = v < 0 ? "-" : "";
    if (k <= n && n <= 21) {
        out += digits + std::string(static_cast<std::size_t>(n - k), '0');
    } else if (0 < n && n <= 21) {
        out += digits.substr(0, static_cast<std::size_t>(n)) + "." + digits.substr(static_cast<std::size_t>(n));
    } else if (-6 < n && n <= 0) {
        out += "0." + std::string(static_cast<std::size_t>(-n), '0') + digits;
    } else {
        out += digits.substr(0, 1) + (k > 1 ? "." + digits.substr(1) : "") + "e" + (n - 1 >= 0 ? "+" : "-") +
               std::to_string(std::abs(n - 1));
    }
    return out;
}

} // namespace decks
} // namespace mln
