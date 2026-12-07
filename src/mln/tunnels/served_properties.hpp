#pragma once

#include <mln/terrain/carving.hpp>
#include <mln/util/feature.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace mln {
namespace tunnels {
namespace served {

/// Reading the properties Barrelman serves in `tunnel_cuts` tiles, as the web's `deck-tile-parse.ts` does.

/// `text` cut at each `separator`
std::vector<std::string_view> split(std::string_view text, char separator);
/// JavaScript's `Number(text)`
double number(std::string_view text);
/// JavaScript's `Number(value)`, NaN for a property that is missing
double number(const PropertyMap&, const char* name);
const std::string* text(const PropertyMap&, const char* name);
/// A profile served as decimetres joined by commas, in metres
std::vector<double> parseProfile(const std::string* text);
/// A served line's exact samples: the first as lng,lat and each after as a step from the last, in 1e-7 degrees
std::vector<terrain::Point> parseLine(const std::string* text);
/// JavaScript's `String(props.id)`
std::string idOf(const PropertyMap&);

} // namespace served
} // namespace tunnels
} // namespace mln
