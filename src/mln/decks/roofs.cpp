#include <mln/decks/roofs.hpp>

#include <mln/decks/deck_geometry.hpp>

namespace mln {
namespace decks {

namespace {

/// Metres past the deck's edges the ground stays down before it banks back up, and how far it banks.
constexpr double shoulder = 0.5;
constexpr double bankOut = 4;

} // namespace

std::map<std::string, terrain::Footprint> roofCuts(std::span<const Stand* const> stands) {
    std::map<std::string, terrain::Footprint> cuts;
    for (const Stand* stand : stands) {
        const auto& [chain, surface] = *stand;
        const auto& points = surface.points;
        const auto& ground = surface.ground;
        if (!surface.roofed || !ground || ground->size() != points.size() || points.size() < 2) continue;
        const auto sides = [&](double m) {
            return terrain::Sides{chain.edges[0] + m, chain.edges[1] + m};
        };
        cuts.insert_or_assign(
            pointKey(points[0]),
            terrain::footprint(
                points, *ground, {*ground, *ground}, sides(shoulder), sides(shoulder), sides(shoulder + bankOut)));
    }
    return cuts;
}

} // namespace decks
} // namespace mln
