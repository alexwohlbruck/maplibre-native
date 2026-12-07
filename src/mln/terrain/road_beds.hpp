#pragma once

#include <mln/terrain/footprint_carve.hpp>
#include <mln/util/feature.hpp>

#include <optional>
#include <string>
#include <vector>

namespace mln {

class GeometryTileLayer;

namespace terrain {

/// Road beds from Barrelman (the web's `road-beds.ts`): stretches of a road on the ground whose carriageway the
/// terrain does not hold level. The ground under the carriageway is filled up to the centreline's height, only ever up.

/// A bed as served: its centreline, the height along it in metres, and its half width.
struct ServedBed {
    std::string key;
    std::vector<Point> points;
    std::vector<double> floor;
    double half;
};

/// A bed from a `tunnel_cuts` tile feature of kind `bed`, or nullopt for one that does not hold together.
std::optional<ServedBed> parseBed(const PropertyMap&);

/// The beds in a `tunnel_cuts` layer that hold together, in feature order.
std::vector<ServedBed> readBeds(const GeometryTileLayer&);

/// The ground filled up under a bed to its floor.
Footprint bedCarving(const ServedBed&);

} // namespace terrain
} // namespace mln
