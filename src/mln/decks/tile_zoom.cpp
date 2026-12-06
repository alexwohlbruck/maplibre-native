#include <mln/decks/tile_zoom.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mln {
namespace decks {

namespace {

constexpr double horizon = 89.25 * std::numbers::pi / 180;
constexpr double levelsOnScreen = 9.314;
constexpr double countRatio = 3;

double integralOfCos(double p, double x1, double x2) {
    constexpr int n = 10;
    double sum = 0;
    for (int i = 0; i < n; i++) {
        sum += ((x2 - x1) / n) * std::pow(std::cos(x1 + ((i + 0.5) / n) * (x2 - x1)), p);
    }
    return sum;
}

} // namespace

TileZoomFrame tileZoomFrame(double zoom, double fov, double pitch, double cameraToCenterDistance, double worldSize) {
    const double behaviour = 2 * ((levelsOnScreen - 1) / std::log2(std::cos(horizon - fov) / std::cos(horizon)) - 1);
    const double centre = cameraToCenterDistance / worldSize;
    const double flat = 2 * integralOfCos(behaviour - 1, 0, fov / 2);
    const double highest = std::min(horizon, pitch + fov / 2);
    const double lowest = std::min(highest, pitch - fov / 2);
    const double count = integralOfCos(behaviour - 1, lowest, highest);
    const double base = zoom - std::log2(std::max(0.5, std::cos(fov / 2))) -
                        std::log2(std::max(1.0, count / flat / countRatio)) / 2;
    return {base, centre, behaviour, centre * std::cos(pitch)};
}

double tileZoomAt(const TileZoomFrame& frame, double across, double height) {
    const auto& [base, centre, behaviour, unused] = frame;
    const double distance = std::hypot(across, height);
    return base + std::log2(centre / distance) + (behaviour * std::log2(height / distance)) / 2;
}

} // namespace decks
} // namespace mln
