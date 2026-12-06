#pragma once

#include <mln/util/mat4.hpp>

#include <array>
#include <chrono>

namespace mln {
namespace globe {

using Clock = std::chrono::system_clock;

/// Unit vector towards the sun in the globe's Earth-fixed axes (x 90°E, y north pole, z null island).
vec3 sunDirection(Clock::time_point);
/// The moon's centre in Earth radii, same axes (SunCalc's low-precision orbit).
vec3 moonPosition(Clock::time_point);
/// Earth-fixed to galactic coordinates, a column-major 3×3 matrix.
std::array<double, 9> galacticRotation(Clock::time_point);
/// The exposure that brightens a view mostly on the night side; `inverse` unprojects GL clip space to the unit sphere.
double meterExposure(const mat4& inverse, const vec3& sun);

/// Eases the exposure towards its target: slowly up (650 ms), quickly down (250 ms).
class Exposure {
public:
    double update(double target, double nowMilliseconds);
    double value() const { return current; }
    bool settled() const { return isSettled; }

private:
    double current = 1;
    bool isSettled = true;
    bool started = false;
    double lastTime = 0;
};

} // namespace globe
} // namespace mln
