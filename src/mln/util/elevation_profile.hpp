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

/// Where each vertex of a line is drawn: `heights` metres plus `ground` times the terrain under it.
struct ElevatedLine {
    std::vector<Point<double>> vertices;
    std::vector<double> heights;
    std::vector<float> ground;
};

/// How far from the line, in tile units, a profile point may lie and still be placed on it.
constexpr double profileSnapTolerance = 8;

/// The line with the profile's points added as vertices, and the height of each vertex. Points within
/// `profileSnapTolerance` of a vertex land on it; a vertex between no two of a run's points takes the height of the
/// run's path where it passes within `reach`.
ElevatedLine elevateLine(const std::vector<Point<double>>& vertices,
                         const std::vector<ElevationRun>& runs,
                         double reach = profileSnapTolerance);

/// The line cut wherever it crosses a grid of `granularity` cells per tile side, so a line drawn off the terrain
/// still follows it between its vertices. GL JS's `subdivideVertexLine`.
std::vector<Point<double>> subdivideLine(const std::vector<Point<double>>& line, uint32_t granularity);

} // namespace util
} // namespace mln
