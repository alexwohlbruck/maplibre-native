#pragma once

#include <mln/decks/mesh_file.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace mln {
namespace decks {

/// The web's `baked/route-overlay.ts`: routes laid over the decks they ride.

/// The line moved `metres` to the right of its direction of travel.
std::vector<Point> besideLine(const std::vector<Point>& points, double metres);

struct RouteLine {
    std::vector<Point> points;
    /// Metres along the route at a lng/lat, searched on from `from`; empty for an unmeasured line.
    std::function<double(double lng, double lat, double from)> measure;
    /// Metres right of its line the route is drawn.
    double offset = 0;
    /// Whether a measured route may ride a deck at a distance along it; empty for anywhere a deck runs its way.
    std::function<bool(double metres)> rides;
};

/// Metres along a route, from and to.
using RouteSpan = std::array<double, 2>;

/// A `DeckVertex` and the metres along its route.
struct RouteVertex {
    std::array<float, 3> position;
    std::array<int8_t, 4> normal;
    std::array<uint8_t, 4> slots;
    float bias;
    std::array<float, 3> spread;
    float lift;
    /// -1 where the route is unmeasured.
    float along;
};
static_assert(sizeof(RouteVertex) == 44);

/// Lays each route over the decks it rides as listed triangles about `origin`; returns, per line, the stretches of a
/// measured one laid.
std::vector<std::vector<RouteSpan>> routeOverlay(std::vector<RouteVertex>& out,
                                                 const std::vector<RouteLine>& lines,
                                                 const std::vector<const DeckSurface*>& surfaces,
                                                 const Point& origin);

} // namespace decks
} // namespace mln
