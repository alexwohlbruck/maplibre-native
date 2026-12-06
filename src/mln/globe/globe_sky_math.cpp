#include <mln/globe/globe_sky_math.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mln {
namespace globe {

namespace {

constexpr double RAD = std::numbers::pi / 180.0;
constexpr double OBLIQUITY = 23.4397 * RAD;
constexpr double EARTH_RADIUS_KM = 6371;

double toDays(Clock::time_point time) {
    const double ms = static_cast<double>(
        std::chrono::duration_cast<std::chrono::milliseconds>(time.time_since_epoch()).count());
    return ms / 86400000.0 - 10957.5;
}

double siderealAngle(double days) {
    return std::fmod(280.16 + 360.9856235 * days, 360.0) * RAD;
}

} // namespace

vec3 sunDirection(Clock::time_point time) {
    const double days = toDays(time);
    const double g = (357.5291 + 0.98560028 * days) * RAD;
    const double L = g + (1.9148 * std::sin(g) + 0.02 * std::sin(2 * g) + 0.0003 * std::sin(3 * g)) * RAD +
                     102.9372 * RAD + std::numbers::pi;
    const double declination = std::asin(std::sin(OBLIQUITY) * std::sin(L));
    const double rightAscension = std::atan2(std::sin(L) * std::cos(OBLIQUITY), std::cos(L));
    const double longitude = (rightAscension - siderealAngle(days)) / RAD;
    const double lngDegrees = std::fmod(std::fmod(longitude, 360.0) + 540.0, 360.0) - 180.0;
    const double lat = declination;
    const double lng = lngDegrees * RAD;
    return {{std::cos(lat) * std::sin(lng), std::sin(lat), std::cos(lat) * std::cos(lng)}};
}

vec3 moonPosition(Clock::time_point time) {
    const double days = toDays(time);
    const double anomaly = (134.963 + 13.064993 * days) * RAD;
    const double latitudeArgument = (93.272 + 13.229350 * days) * RAD;
    const double longitude = (218.316 + 13.176396 * days) * RAD + 6.289 * RAD * std::sin(anomaly);
    const double latitude = 5.128 * RAD * std::sin(latitudeArgument);
    const double distance = (385001 - 20905 * std::cos(anomaly)) / EARTH_RADIUS_KM;
    const double x = std::cos(latitude) * std::cos(longitude);
    const double y = std::cos(latitude) * std::sin(longitude) * std::cos(OBLIQUITY) -
                     std::sin(latitude) * std::sin(OBLIQUITY);
    const double z = std::cos(latitude) * std::sin(longitude) * std::sin(OBLIQUITY) +
                     std::sin(latitude) * std::cos(OBLIQUITY);
    const double angle = siderealAngle(days);
    return {{distance * (y * std::cos(angle) - x * std::sin(angle)),
             distance * z,
             distance * (x * std::cos(angle) + y * std::sin(angle))}};
}

std::array<double, 9> galacticRotation(Clock::time_point time) {
    static constexpr double equatorialToGalactic[3][3] = {{-0.0548755604, -0.8734370902, -0.4838350155},
                                                          {0.4941094279, -0.4448296300, 0.7469822445},
                                                          {-0.8676661490, -0.1980763734, 0.4559837762}};
    const double angle = siderealAngle(toDays(time));
    const double s = std::sin(angle);
    const double c = std::cos(angle);
    std::array<double, 9> matrix{};
    for (int row = 0; row < 3; ++row) {
        const auto& [x, y, z] = equatorialToGalactic[row];
        matrix[row] = -x * s + y * c;
        matrix[row + 3] = z;
        matrix[row + 6] = x * c + y * s;
    }
    return matrix;
}

double meterExposure(const mat4& inverse, const vec3& sun) {
    const auto point = [&](double x, double y, double z) -> vec3 {
        const double w = inverse[3] * x + inverse[7] * y + inverse[11] * z + inverse[15];
        return {{(inverse[0] * x + inverse[4] * y + inverse[8] * z + inverse[12]) / w,
                 (inverse[1] * x + inverse[5] * y + inverse[9] * z + inverse[13]) / w,
                 (inverse[2] * x + inverse[6] * y + inverse[10] * z + inverse[14]) / w}};
    };
    double daylight = 0;
    int count = 0;
    for (int y = -5; y <= 5; ++y) {
        for (int x = -5; x <= 5; ++x) {
            const vec3 near = point(x / 5.0, y / 5.0, -1);
            const vec3 far = point(x / 5.0, y / 5.0, 0);
            vec3 ray = {{far[0] - near[0], far[1] - near[1], far[2] - near[2]}};
            const double length = std::hypot(ray[0], ray[1], ray[2]);
            if (length == 0 || std::isnan(length)) continue;
            for (auto& value : ray) value /= length;
            const double along = -(near[0] * ray[0] + near[1] * ray[1] + near[2] * ray[2]);
            double distanceSquared = 0;
            for (int i = 0; i < 3; ++i) distanceSquared += std::pow(near[i] + ray[i] * along, 2);
            if (along < 0 || distanceSquared > 1) continue;
            const double hit = along - std::sqrt(1 - distanceSquared);
            double illumination = 0;
            for (int i = 0; i < 3; ++i) illumination += (near[i] + ray[i] * hit) * sun[i];
            const double t = std::clamp((illumination + 0.2) / 0.55, 0.0, 1.0);
            daylight += t * t * (3 - 2 * t);
            ++count;
        }
    }
    const double darkness = count ? 1 - daylight / count : 0;
    return 1 + 1.9 * darkness * darkness;
}

double Exposure::update(double target, double nowMilliseconds) {
    const double elapsed = started ? std::clamp(nowMilliseconds - lastTime, 0.0, 100.0) : 0.0;
    started = true;
    lastTime = nowMilliseconds;
    const double duration = target > current ? 650 : 250;
    current += (target - current) * (1 - std::exp(-elapsed / duration));
    isSettled = std::abs(target - current) < 0.01;
    if (isSettled) current = target;
    return current;
}

} // namespace globe
} // namespace mln
