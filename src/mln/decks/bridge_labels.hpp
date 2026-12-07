#pragma once

#include <mapbox/feature.hpp>

#include <array>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mln {
namespace decks {

/// Road names and one-way arrows stood on the 3D bridge decks (the web's `bridge-labels.ts`): the stretch of each line
/// over a deck is copied out with the deck surface's heights along it, in the `symbol-elevation-profile` format.

using LngLat = std::array<double, 2>;
/// Longitude, latitude and metres up.
using Sample = std::array<double, 3>;
/// West, south, east, north.
using Box = std::array<double, 4>;
using Feature = mapbox::feature::feature<double>;

/// Metres up the deck surface is drawn at a point, or nullopt off every deck.
using SurfaceAt = std::function<std::optional<double>(double lng, double lat)>;
/// Whether a line at a point, heading along `heading`, rides a bridge rather than passing beneath one.
using Rides = std::function<bool(const LngLat& p, const LngLat& heading)>;

/// Metres between the heights read along a line.
inline constexpr double sampleStep = 5;

/// The basemap source layers whose labels are raised, each copied into a source of its own.
inline constexpr std::array<std::string_view, 2> raisedSourceLayers = {"transportation", "transportation_name"};
std::string raisedSource(std::string_view sourceLayer);
std::string raisedLayerId(std::string_view id);

inline const Rides ridesAlways = [](const LngLat&, const LngLat&) {
    return true;
};

/// The stretches of `line` over a deck, each point with the deck's height there.
std::vector<std::vector<Sample>> deckStretches(const std::vector<LngLat>& line,
                                               const SurfaceAt& surfaceAt,
                                               double step = sampleStep,
                                               const Rides& rides = ridesAlways);

/// A run of the profile format: degrees ×1e7 as deltas after the first point, heights in decimetres.
std::string encodeProfile(const std::vector<Sample>&);

/// A line or multi-line's lines; none for any other geometry.
std::vector<std::vector<LngLat>> lines(const mapbox::geometry::geometry<double>&);

/// Whether a line rides one of `bridges`: near one of its segments and running the same way, either direction.
Rides ridesBridges(const std::vector<std::vector<LngLat>>& bridges);

/// Where decks are: each footprint's box, and whether a point is close enough to one to stand on it or beside it.
struct DeckReach {
    std::vector<Box> boxes;
    std::function<bool(double lng, double lat)> near;
};

/// The ground within reach of the decks, as grid cells.
DeckReach deckReach(const mapbox::geometry::multi_polygon<double>& footprints);

/// Each stretch of `features` over a deck, as a line with its `elevation` profile and the feature's own properties. A
/// line clear of every deck's box is never sampled, and one repeated across tiles is copied once.
std::vector<Feature> raisedLabelFeatures(std::span<const Feature> features,
                                         const DeckReach& decks,
                                         const SurfaceAt& surfaceAt,
                                         const Rides& rides = ridesAlways);

struct RaisedLabels {
    std::vector<Feature> transportation;
    std::vector<Feature> transportationName;
};

/// One tile's raised labels: names are raised only where they run along one of the tile's bridge roads.
RaisedLabels raisedTileLabels(std::span<const Feature> roads,
                              std::span<const Feature> names,
                              const DeckReach& decks,
                              const SurfaceAt& surfaceAt);

/// The ground under raised stretches, where their flat labels would lie beneath them.
mapbox::geometry::multi_polygon<double> stretchFootprints(std::span<const Feature> stretches);

} // namespace decks
} // namespace mln
