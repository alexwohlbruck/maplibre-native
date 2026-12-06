#pragma once

#include <mln/tunnels/portal_mesh.hpp>

#include <string>
#include <vector>

namespace mln {

class GeometryTileData;
class GeometryTileLayer;

namespace tunnels {

/// The source-layer Barrelman serves its tunnel cuts in
constexpr const char* cutsSourceLayer = "tunnel_cuts";

/// Each feature's properties in the named layer of a vector tile; none where the tile has no such layer
std::vector<PropertyMap> layerProperties(const GeometryTileData&, const std::string& name);

/// The cuts in a `tunnel_cuts` layer that hold together, in feature order. Its road beds are read with P5.
std::vector<ServedCut> readCuts(const GeometryTileLayer&);

} // namespace tunnels
} // namespace mln
