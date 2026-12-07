#include <mln/terrain/road_beds.hpp>
#include <mln/tunnels/served_properties.hpp>

#include <mln/decks/deck_geometry.hpp>
#include <mln/tile/geometry_tile_data.hpp>
#include <mln/util/string.hpp>

#include <cctype>
#include <cstdlib>
#include <limits>
#include <string_view>

namespace mln {
namespace terrain {

using tunnels::served::idOf;
using tunnels::served::number;
using tunnels::served::parseLine;
using tunnels::served::parseProfile;
using tunnels::served::text;

namespace {

/// Metres past the carriageway over which the fill comes down to the ground: near enough a retaining wall.
constexpr double bankOut = 0.5;

} // namespace

std::optional<ServedBed> parseBed(const PropertyMap& props) {
    const auto* kind = text(props, "kind");
    if (!kind || *kind != "bed") return std::nullopt;
    auto points = parseLine(text(props, "line"));
    auto floor = parseProfile(text(props, "floor"));
    const double half = number(props, "left_edge");
    if (points.size() < 2 || floor.size() != points.size() || !(half > 0)) return std::nullopt;
    return ServedBed{.key = idOf(props), .points = std::move(points), .floor = std::move(floor), .half = half};
}

std::vector<ServedBed> readBeds(const GeometryTileLayer& layer) {
    std::vector<ServedBed> beds;
    for (std::size_t i = 0; i < layer.featureCount(); i++) {
        if (auto bed = parseBed(layer.getFeature(i)->getProperties())) beds.push_back(std::move(*bed));
    }
    return beds;
}

Footprint bedCarving(const ServedBed& bed) {
    return footprint(bed.points,
                     bed.floor,
                     {bed.floor, bed.floor},
                     {bed.half, bed.half},
                     {bed.half, bed.half},
                     {bed.half + bankOut, bed.half + bankOut},
                     true);
}

} // namespace terrain
} // namespace mln
