#pragma once

#include <mln/map/shading_options.hpp>
#include <mln/shading/sun_light.hpp>

#include <array>
#include <optional>
#include <vector>

namespace mln {
namespace shading {

/// Texels on a side of the footprints drawn from overhead.
constexpr uint32_t occlusionSize = 1024;

/// The ground effects' strength at a zoom: they ramp in over `fadeZoom` levels past `minZoom`.
double groundOpacity(const ShadingOptions&, double zoom);

/// The occlusion's share looking down at `pitch` degrees: `topDownOpacity` straight down, 1 by `topDownPitch`.
double occlusionPitchFade(const ShadingOptions&, double pitch);

/// How much of the shadows and occlusion shows at `pitch` degrees.
double visibility(const ShadingOptions&, double pitch);

/// The occlusion's radius on the ground in metres, at a zoom and a mercator y, for a view of `width` × `height`
/// logical pixels drawn at `pixelRatio`.
double occlusionRadius(const ShadingOptions&, double zoom, double y, double width, double height, double pixelRatio);

/// The square of ground about the view the occlusion and the lamplight are drawn over, from overhead, at a zoom held
/// per half zoom.
struct Overhead {
    Region region;
    Mat4 overhead{};
    Mat4 uv{};
    double zoom = 0;
};
Overhead overhead(double zoom, double centreX, double centreY);

/// A blur of `metres` on the ground, in texels of the 1024 map over a region.
double sigmaTexels(double metres, const Region&);

/// The mip level the blur reads, where the sigma is two to four texels.
int blurLevel(double sigma);

/// The ground the sun's shadows are cast over: the view's corners (mercator) about its centre, each pulled in to the
/// reach shadows are worth casting over at this zoom.
Region sunRegion(double centreX, double centreY, const std::array<std::array<double, 2>, 4>& corners, double zoom);

/// The fixed z14 grid a shaded tile's walls are measured on, so facades do not jump between zooms: metres a tile unit
/// spans, and the tile's corner within its z14 tile in tile units.
struct WallGrid {
    float unitMetres = 0;
    std::array<float, 2> origin{};
};
WallGrid wallGrid(uint8_t z, uint32_t x, uint32_t y);

/// Whether a value from a zoom curve moves as the zoom crosses its tile's level `z`: a curve does only between its
/// first and last stops, and holds its end values beyond them. No stops (unknown) counts as moving.
bool changesOverTileZoom(double z, const std::vector<double>& zoomStops);

} // namespace shading
} // namespace mln
