#pragma once

#include <array>

namespace mln {
namespace decks {

/// What a frame shares of the zoom a source's tiles load at across a pitched view (GL JS's
/// `createCalculateTileZoomFunction(9.314, 3)`): the zoom a point at the centre's distance straight below the camera
/// would get, the camera's distance to the centre, how strongly the angle lowers it, and the camera's height over the
/// centre, distances in mercator units. The deck shader adds each point's own share.
using TileZoomFrame = std::array<double, 4>;

TileZoomFrame tileZoomFrame(double zoom, double fov, double pitch, double cameraToCenterDistance, double worldSize);

/// The tile zoom at a point `across` from the camera on the ground and `height` under it, as the deck shader works it.
double tileZoomAt(const TileZoomFrame&, double across, double height);

} // namespace decks
} // namespace mln
