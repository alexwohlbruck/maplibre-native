#pragma once

#include <mln/decks/mesh_file.hpp>

#include <array>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace mln {
namespace decks {

/// The web's `deck-geometry.ts`: mercator points, x east and y south, 0 to 1 across the world.

/// Metres from a deck's centreline to one side (0 left, 1 right) at vertex `i`, or `t` of the way to the next.
double sideAt(const Chain&, int side, std::size_t i, double t = 0);

/// Metres per mercator unit at a mercator y.
double metresPerUnit(double y);

/// A line's bounds, grown by `metres` (measured at its first point) all round.
Bounds boundsOf(const std::vector<Point>&, double metres = 0);

inline bool holds(const Bounds& b, const Point& p) {
    return p[0] >= b.minX && p[0] <= b.maxX && p[1] >= b.minY && p[1] <= b.maxY;
}

/// A line cut to a box, as the runs of it that lie inside.
std::vector<std::vector<Point>> clip(const std::vector<Point>&, const Bounds&);

/// Where a point lies beside a line (the web's `beside`).
struct Beside {
    double distance;
    /// Left in the sense of the deck mesh.
    bool left;
    /// Alongside a segment, rather than off either end of the line.
    bool alongside;
    /// The segment, by the index of its second point, and how far along it.
    std::size_t segment;
    double t;
};
/// `segments`, by the index of their second point, limits the search to those.
Beside beside(const std::vector<Point>&, const Point&, const std::vector<std::size_t>* segments = nullptr);

/// Distances along a line in metres, from its first point.
std::vector<double> along(const std::vector<Point>&);

/// Metres across a cell of a segment index.
inline constexpr double indexCell = 24;

inline int64_t cellKey(int64_t x, int64_t y) {
    return x * 4194304 + y;
}

/// A line's segments by grid cell, each by the index of its second point.
struct SegmentIndex {
    double cell;
    std::unordered_map<int64_t, std::vector<std::size_t>> cells;
};
SegmentIndex segmentIndex(const std::vector<Point>&);

/// The segments of an indexed line that may lie within `metres` of a point; a segment can appear more than once.
std::vector<std::size_t> nearSegments(const SegmentIndex&, const Point&, double metres);

/// A line with points added so no segment is longer than `step` metres.
std::vector<Point> densify(const std::vector<Point>&, double step);

/// A web-mercator point for a longitude and latitude, and back.
Point mercator(double lng, double lat);
std::array<double, 2> unmercator(const Point&);

/// A number as JavaScript's `String(number)` writes it.
std::string jsNumber(double);

/// A point as the web's `${x},${y}` keys it.
inline std::string pointKey(const Point& p) {
    return jsNumber(p[0]) + "," + jsNumber(p[1]);
}

} // namespace decks
} // namespace mln
