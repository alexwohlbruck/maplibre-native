#pragma once

#include <mln/tile/tile_id.hpp>
#include <mln/util/geometry.hpp>

#include <optional>
#include <string_view>
#include <vector>

namespace mln {
namespace util {

/// A stretch of a line off the ground, in the format of `line-elevation-profile` and
/// `symbol-elevation-profile`: points in tile units with heights in metres, over sea level or,
/// when `relative`, over the terrain under them.
struct ElevationRun {
    std::vector<Point<double>> points;
    std::vector<double> heights;
    bool relative = false;
};

/// Decodes a profile string into runs in the units of the tile `canonical`.
std::vector<ElevationRun> parseElevationProfile(std::string_view profile, const CanonicalTileID& canonical);

struct RunHeight {
    double height;
    std::size_t run;
};

/// The height of the nearest run whose path passes within `reach` of `point`, interpolated along it there.
std::optional<RunHeight> nearestOnRun(const std::vector<ElevationRun>& runs, Point<double> point, double reach);

} // namespace util
} // namespace mln
