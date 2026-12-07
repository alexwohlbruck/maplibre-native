#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace mln {

/// The map's own colours for a landmark's planting and walkways, sRGB 0-1 (the web's `LandmarkSurfaces`).
struct LandmarkSurfaces {
    std::array<float, 3> foliage;
    /// The bluer green foliage drifts toward, patch by patch.
    std::array<float, 3> foliageAlt;
    std::array<float, 3> bark;
    std::array<float, 3> grass;
    std::array<float, 3> path;
    std::array<float, 3> pathCasing;

    bool operator==(const LandmarkSurfaces&) const = default;
};

/// How the map draws 3D landmarks (`Map::setLandmarks`) as the web app's `LandmarkLayer` does: hand-made models placed
/// from Barrelman's `landmarks` tiles, each standing in for the buildings it replaces.
struct LandmarkOptions {
    /// The vector source of placements, and its source-layer.
    std::string sourceID = "landmarks";
    std::string sourceLayer = "landmarks";
    /// Where a model is fetched from, `{file}` standing for its content-addressed file name. Empty: beside the source's
    /// tiles, `<tile URL up to /{z}>/models/{file}`, as Barrelman serves them.
    std::string modelURL;
    /// The layer the landmarks are drawn under. Empty or missing: the style's `parchment:object-anchor` metadata, or
    /// the first symbol layer without it.
    std::string beforeLayerID;
    /// The night map's colours and lights instead of the day's.
    bool dark = false;
    /// The map's colours for lawns, walkways and planting; the flavor's defaults when unset.
    std::optional<LandmarkSurfaces> surfaces;
    /// Below 1 the landmarks draw see-through and write no depth (the buildings' opacity over an indoor basement).
    float opacity = 1;
    /// Hold moving parts at rest, for someone who prefers reduced motion.
    bool reducedMotion = false;
    /// OSM refs of buildings a floor plan is showing the inside of; a landmark standing in for one steps aside.
    std::vector<std::string> indoorBuildings;

    bool operator==(const LandmarkOptions&) const = default;
};

} // namespace mln
