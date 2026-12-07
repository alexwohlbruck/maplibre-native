#pragma once

#include <mln/decks/mesh_file.hpp>

#include <mapbox/geometry/multi_polygon.hpp>

#include <array>
#include <span>
#include <vector>

namespace mln {
namespace decks {

/// A deck's line and the metres from it to each edge.
struct DeckLine {
    std::vector<Point> points;
    std::array<double, 2> edges;
};

/// The ground each deck covers in longitude and latitude, one polygon a deck, for a `within` filter (the web's
/// `footprints.ts`).
mapbox::geometry::multi_polygon<double> deckFootprints(std::span<const DeckLine>);
mapbox::geometry::multi_polygon<double> deckFootprints(std::span<const Chain* const>);

} // namespace decks
} // namespace mln
