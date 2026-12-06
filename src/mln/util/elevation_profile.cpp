#include <mln/util/elevation_profile.hpp>
#include <mln/util/constants.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <numbers>

namespace mln {
namespace util {

namespace {

constexpr char relativePrefix = '~';

double tileX(double lng, const CanonicalTileID& canonical) {
    return ((lng + 180) / 360 * (1 << canonical.z) - canonical.x) * EXTENT;
}

double tileY(double lat, const CanonicalTileID& canonical) {
    const double sin = std::sin(lat * std::numbers::pi / 180);
    const double y = 0.5 - std::log((1 + sin) / (1 - sin)) / (4 * std::numbers::pi);
    return (y * (1 << canonical.z) - canonical.y) * EXTENT;
}

std::string_view trim(std::string_view text) {
    const auto first = text.find_first_not_of(" \t\n\r");
    if (first == std::string_view::npos) return {};
    return text.substr(first, text.find_last_not_of(" \t\n\r") - first + 1);
}

// As JavaScript's Number(): blank is 0, anything not wholly a number is not finite.
std::optional<double> parseNumber(std::string_view text) {
    text = trim(text);
    if (text.empty()) return 0.0;
    const std::string copy(text);
    char* end = nullptr;
    const double value = std::strtod(copy.c_str(), &end);
    if (end != copy.c_str() + copy.size() || !std::isfinite(value)) return std::nullopt;
    return value;
}

template <typename Fn>
void split(std::string_view text, char separator, Fn&& fn) {
    while (true) {
        const auto at = text.find(separator);
        fn(text.substr(0, at));
        if (at == std::string_view::npos) return;
        text.remove_prefix(at + 1);
    }
}

} // namespace

std::vector<ElevationRun> parseElevationProfile(std::string_view profile, const CanonicalTileID& canonical) {
    std::vector<ElevationRun> runs;
    if (profile.empty()) return runs;
    split(profile, ';', [&](std::string_view text) {
        const bool relative = !text.empty() && text.front() == relativePrefix;
        if (relative) text.remove_prefix(1);
        std::vector<double> values;
        bool finite = true;
        split(text, ',', [&](std::string_view value) {
            const auto number = parseNumber(value);
            finite = finite && number;
            values.push_back(number.value_or(0));
        });
        if (!finite || values.size() < 6 || values.size() % 3 != 0) return;
        ElevationRun run{.points = {}, .heights = {}, .relative = relative};
        double lng = 0;
        double lat = 0;
        for (std::size_t i = 0; i < values.size(); i += 3) {
            lng += values[i];
            lat += values[i + 1];
            run.points.emplace_back(tileX(lng * 1e-7, canonical), tileY(lat * 1e-7, canonical));
            run.heights.push_back(values[i + 2] / 10);
        }
        runs.push_back(std::move(run));
    });
    return runs;
}

std::optional<RunHeight> nearestOnRun(const std::vector<ElevationRun>& runs, Point<double> point, double reach) {
    std::optional<RunHeight> best;
    double bestDistance = 0;
    for (std::size_t r = 0; r < runs.size(); ++r) {
        const auto& points = runs[r].points;
        const auto& heights = runs[r].heights;
        for (std::size_t i = 1; i < points.size(); ++i) {
            const auto& a = points[i - 1];
            const auto& b = points[i];
            const double dx = b.x - a.x;
            const double dy = b.y - a.y;
            const double length2 = dx * dx + dy * dy;
            const double t = length2 ? std::clamp(((point.x - a.x) * dx + (point.y - a.y) * dy) / length2, 0.0, 1.0)
                                     : 0.0;
            const double distance = std::hypot(a.x + dx * t - point.x, a.y + dy * t - point.y);
            if (distance <= reach && (!best || distance < bestDistance)) {
                best = RunHeight{.height = heights[i - 1] + (heights[i] - heights[i - 1]) * t, .run = r};
                bestDistance = distance;
            }
        }
    }
    return best;
}

} // namespace util
} // namespace mln
