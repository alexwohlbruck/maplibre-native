#include <mln/shading/shading_frame.hpp>

#include <algorithm>
#include <cmath>

namespace mln {
namespace shading {

namespace {

/// Metres from the view's centre the ground occlusion reaches at zoom 16; it halves with each zoom.
constexpr double occlusionReach = 700;
/// Metres from the view's centre shadows are cast at zoom 16.
constexpr double sunReach = 2500;
/// The tile size the camera's zoom is measured in.
constexpr double tileSize = 512;

double clamp01(double t) {
    return std::clamp(t, 0.0, 1.0);
}

double smooth(double t) {
    return t * t * (3 - 2 * t);
}

} // namespace

double groundOpacity(const ShadingOptions& options, double zoom) {
    return smooth(clamp01((zoom - options.minZoom) / std::max<double>(options.fadeZoom, 0.001)));
}

double occlusionPitchFade(const ShadingOptions& options, double pitch) {
    return options.topDownOpacity +
           (1 - options.topDownOpacity) * smooth(clamp01(pitch / std::max<double>(options.topDownPitch, 0.001)));
}

double visibility(const ShadingOptions& options, double pitch) {
    if (!options.visibilityPitchRamp) {
        return options.visibility;
    }
    const auto [from, to] = *options.visibilityPitchRamp;
    const double t = to > from ? clamp01((pitch - from) / (to - from)) : (pitch >= to ? 1.0 : 0.0);
    return options.visibility * smooth(t);
}

double occlusionRadius(
    const ShadingOptions& options, double zoom, double y, double width, double height, double pixelRatio) {
    const double t = clamp01((zoom - options.minZoom) / (options.maxZoom - options.minZoom));
    const double pixels = std::min(options.aoRadiusMin + t * (options.aoRadiusMax - options.aoRadiusMin),
                                   0.2 * std::max(width, height) * pixelRatio);
    return pixels / (tileSize * std::exp2(zoom) * perMetreAt(y) * pixelRatio);
}

Overhead overhead(double zoom, double centreX, double centreY) {
    const double held = std::floor(zoom * 2) / 2;
    const auto region = steadyRegion(centreX, centreY, occlusionReach * std::exp2(16 - held) * perMetreAt(centreY));
    const auto matrix = overheadMatrix(region);
    return {.region = region, .overhead = matrix, .uv = multiply(clipToUV, matrix), .zoom = held};
}

double sigmaTexels(double metres, const Region& region) {
    return metres * perMetreAt(region.y) / (region.half * 2) * occlusionSize;
}

int blurLevel(double sigma) {
    return std::clamp(static_cast<int>(std::floor(std::log2(sigma / 2))), 0, 4);
}

Region sunRegion(double centreX, double centreY, const std::array<std::array<double, 2>, 4>& corners, double zoom) {
    const double reach = sunReach * std::exp2(16 - zoom) * perMetreAt(centreY);
    double minX = 0, minY = 0, maxX = 0, maxY = 0;
    for (const auto& [x, y] : corners) {
        double dx = x - centreX;
        double dy = y - centreY;
        const double d = std::hypot(dx, dy);
        if (!(d <= reach)) {
            // A corner past the horizon unprojects to nowhere: it reaches as far as shadows are cast
            const double scale = std::isfinite(d) && d > 0 ? reach / d : 0;
            dx *= scale;
            dy *= scale;
        }
        minX = std::min(minX, dx);
        minY = std::min(minY, dy);
        maxX = std::max(maxX, dx);
        maxY = std::max(maxY, dy);
    }
    const double half = std::max(maxX - minX, maxY - minY) / 2;
    return steadyRegion(centreX + (minX + maxX) / 2, centreY + (minY + maxY) / 2, std::max(half, 1e-9));
}

WallGrid wallGrid(uint8_t z, uint32_t x, uint32_t y) {
    const uint32_t within = 1u << std::max(0, z - 14);
    const uint32_t row = y / within;
    const double tiles = std::exp2(std::min<int>(z, 14));
    const double tileMetres = 1 / (perMetreAt((row + 0.5) / tiles) * tiles);
    return {.unitMetres = static_cast<float>(tileMetres / 8192 / within),
            .origin = {static_cast<float>((x % within) * 8192), static_cast<float>((y % within) * 8192)}};
}

bool changesOverTileZoom(double z, const std::vector<double>& zoomStops) {
    if (zoomStops.empty()) {
        return true;
    }
    return z < zoomStops.back() && z + 1 > zoomStops.front();
}

} // namespace shading
} // namespace mln
