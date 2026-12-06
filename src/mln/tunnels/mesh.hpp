#pragma once

#include <mln/terrain/carving.hpp>

#include <array>
#include <vector>

namespace mln {
namespace tunnels {

using terrain::Point;

/// Flat-shaded triangles, three floats a vertex for each of position, normal and colour (the web's `Mesh`)
struct Mesh {
    std::vector<double> position;
    std::vector<double> normal;
    std::vector<double> color;

    std::size_t vertexCount() const { return position.size() / 3; }
};

using Rgb = std::array<double, 3>;
using Vertex3 = std::array<double, 3>;

/// Distances along a line in metres, from its first point
std::vector<double> along(const std::vector<Point>& points);

/// A web-mercator point, 0-1 across the world, for a longitude and latitude
Point mercator(double lng, double lat);

struct Edges {
    Point left;
    Point right;
};

/// A line's left and right edges, `edges` metres out, relative to `origin`; mitred at each vertex, the mitre capped
/// so a hairpin does not spike
std::vector<Edges> outline(const std::vector<Point>& points, std::array<double, 2> edges, const Point& origin);

/// A triangle, flat-shaded by its winding
void triangle(Mesh&, const Vertex3& a, const Vertex3& b, const Vertex3& c, const Rgb& color);

/// Two triangles, a-b-c and a-c-d
void quad(Mesh&, const Vertex3& a, const Vertex3& b, const Vertex3& c, const Vertex3& d, const Rgb& color);

} // namespace tunnels
} // namespace mln
