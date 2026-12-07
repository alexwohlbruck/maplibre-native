#pragma once

#include <mln/objects/gather.hpp>
#include <mln/objects/object_instance.hpp>

#include <optional>
#include <string>
#include <vector>

namespace mln {
namespace objects {

/// The web's `lines.ts` and `power.ts`: fences, walls, hedges, guard rails and catenary as spans along each segment
/// with joints between, and power lines as structures and conductors over the network rejoined across tiles.

/// One span or joint a tile piece of a line places.
struct LinePlacement {
    double lng, lat;
    std::string model;
    double bearing;
    std::optional<double> length;
    int32_t seed;
};

/// Compass bearing and length in metres from a to b, flat-earth over a segment.
struct Measure {
    double bearing, length;
};
Measure measure(const LngLat& a, const LngLat& b);
/// The bearing halfway between two.
double between(double b1, double b2);

/// `bounds` is the tile piece's, in degrees (west, south, east, north).
std::vector<LinePlacement> placeLine(const std::string& kind,
                                     const std::vector<std::vector<LngLat>>& lines,
                                     const std::optional<std::array<double, 4>>& bounds);
ObjectInstance lineInstance(const std::string& kind, const std::optional<Value>& tagHeight, const LinePlacement&);

bool isPowerKind(const std::optional<std::string>& kind);

/// Every structure and conductor the loaded power lines hold, each placed once.
std::vector<ObjectInstance> powerNetwork(const std::vector<const SourceFeature*>& features);

} // namespace objects
} // namespace mln
