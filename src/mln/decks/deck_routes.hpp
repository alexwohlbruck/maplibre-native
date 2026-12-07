#pragma once

#include <mln/decks/route_overlay.hpp>
#include <mln/map/decks.hpp>

namespace mln {
namespace decks {

/// Metres along a measured line nearest a point, searched on from the segment under `from` (the web's
/// `distanceAlong` in `nav-route.ts`, equirectangular about the point).
double distanceAlong(
    const std::vector<LatLng>& line, const std::vector<double>& distances, double lng, double lat, double from);

/// A route as the overlay lays it: its line in mercator, measured along `distances` and riding only `rides`.
RouteLine routeLineOf(const DeckRoute&);

} // namespace decks
} // namespace mln
