#include <mln/shading/terrain_relief.hpp>

#include <cmath>
#include <numbers>

namespace mln {
namespace shading {

namespace {
/// GL JS's `earthRadius`, so the slopes match the web's.
constexpr double earthRadius = 6371008.8;
} // namespace

TerrainRelief terrainRelief(const std::array<float, 3>& light, float intensity, float strength, uint8_t z, uint32_t y) {
    if (!(strength > 0)) {
        return {};
    }
    double length = std::hypot(light[0], light[1], light[2]);
    if (length == 0) length = 1;
    const double tiles = std::exp2(z);
    const double n = std::numbers::pi - 2 * std::numbers::pi * (y + 0.5) / tiles;
    const double latitude = std::atan(std::sinh(n));
    const double unitMetres = 2 * std::numbers::pi * earthRadius * std::cos(latitude) / tiles / 8192;
    return {.light = {static_cast<float>(light[0] / length),
                      static_cast<float>(light[1] / length),
                      static_cast<float>(light[2] / length),
                      strength},
            .scale = {static_cast<float>(unitMetres), intensity}};
}

} // namespace shading
} // namespace mln
