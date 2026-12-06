#include <mln/util/elevation_profile.hpp>
#include <mln/util/constants.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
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

namespace {

constexpr double vertexEpsilon = 1e-6;

struct Placement {
    std::size_t segment;
    double t;
    double distance;
};

// Where on the line, searched from `from` onwards, a point falls; empty if it lies off the line.
std::optional<Placement> place(const std::vector<Point<double>>& vertices, Point<double> point, std::size_t from) {
    std::optional<Placement> best;
    for (std::size_t i = from; i + 1 < vertices.size(); ++i) {
        const auto& a = vertices[i];
        const auto& b = vertices[i + 1];
        const double dx = b.x - a.x;
        const double dy = b.y - a.y;
        const double length2 = dx * dx + dy * dy;
        const double t = length2 ? std::clamp(((point.x - a.x) * dx + (point.y - a.y) * dy) / length2, 0.0, 1.0) : 0.0;
        const double distance = std::hypot(a.x + dx * t - point.x, a.y + dy * t - point.y);
        if (distance <= profileSnapTolerance && (!best || distance < best->distance)) {
            best = Placement{.segment = i, .t = t, .distance = distance};
        }
    }
    return best;
}

// Fills in the vertices between two placed points of one run, by distance along the line.
void interpolate(const std::vector<Point<double>>& vertices, std::vector<double>& heights, std::vector<int>& runOf) {
    std::vector<double> along(vertices.size(), 0.0);
    for (std::size_t i = 1; i < vertices.size(); ++i) {
        along[i] = along[i - 1] + std::hypot(vertices[i].x - vertices[i - 1].x, vertices[i].y - vertices[i - 1].y);
    }
    std::optional<std::size_t> last;
    for (std::size_t i = 0; i < vertices.size(); ++i) {
        if (runOf[i] < 0) continue;
        if (last && runOf[*last] == runOf[i] && i - *last > 1) {
            const double span = along[i] - along[*last];
            for (std::size_t k = *last + 1; k < i; ++k) {
                const double f = span ? (along[k] - along[*last]) / span : 0.0;
                heights[k] = heights[*last] + (heights[i] - heights[*last]) * f;
                runOf[k] = runOf[i];
            }
        }
        last = i;
    }
}

} // namespace

ElevatedLine elevateLine(const std::vector<Point<double>>& vertices,
                         const std::vector<ElevationRun>& runs,
                         double reach) {
    struct Placed {
        std::size_t segment;
        double t;
        double height;
        int run;
    };
    std::vector<Placed> placed;
    for (std::size_t r = 0; r < runs.size(); ++r) {
        std::size_t from = 0;
        for (std::size_t i = 0; i < runs[r].points.size(); ++i) {
            const auto hit = place(vertices, runs[r].points[i], from);
            if (!hit) continue;
            from = hit->segment;
            // A point within the snap of a vertex is that vertex, rather than a sliver beside it at another height.
            const auto& a = vertices[hit->segment];
            const auto& b = vertices[hit->segment + 1];
            const double length = std::hypot(b.x - a.x, b.y - a.y);
            const double t = hit->t * length <= profileSnapTolerance         ? 0.0
                             : (1 - hit->t) * length <= profileSnapTolerance ? 1.0
                                                                             : hit->t;
            const bool next = t >= 1 - vertexEpsilon;
            placed.push_back(Placed{.segment = hit->segment + (next ? 1 : 0),
                                    .t = next ? 0.0 : t,
                                    .height = runs[r].heights[i],
                                    .run = static_cast<int>(r)});
        }
    }
    std::stable_sort(placed.begin(), placed.end(), [](const Placed& a, const Placed& b) {
        return a.segment != b.segment ? a.segment < b.segment : a.t < b.t;
    });

    ElevatedLine out;
    std::vector<int> runOf;
    std::size_t p = 0;
    for (std::size_t i = 0; i < vertices.size(); ++i) {
        out.vertices.push_back(vertices[i]);
        out.heights.push_back(0);
        runOf.push_back(-1);
        for (; p < placed.size() && placed[p].segment == i; ++p) {
            const auto& point = placed[p];
            if (point.t <= vertexEpsilon) {
                out.heights.back() = point.height;
                runOf.back() = point.run;
                continue;
            }
            const auto& a = vertices[i];
            const auto& b = vertices[i + 1];
            out.vertices.emplace_back(a.x + (b.x - a.x) * point.t, a.y + (b.y - a.y) * point.t);
            out.heights.push_back(point.height);
            runOf.push_back(point.run);
        }
    }
    interpolate(out.vertices, out.heights, runOf);
    for (std::size_t i = 0; i < out.vertices.size(); ++i) {
        if (runOf[i] >= 0) continue;
        if (const auto on = nearestOnRun(runs, out.vertices[i], reach)) {
            out.heights[i] = on->height;
            runOf[i] = static_cast<int>(on->run);
        }
    }
    out.ground.reserve(runOf.size());
    for (const int r : runOf) {
        out.ground.push_back(r < 0 || runs[r].relative ? 1.0f : 0.0f);
    }
    return out;
}

std::vector<Point<double>> subdivideLine(const std::vector<Point<double>>& line, uint32_t granularity) {
    if (line.size() < 2) return {};
    if (granularity < 2) return line;

    const double cellSize = std::floor(static_cast<double>(EXTENT) / granularity);
    std::vector<Point<double>> out{line.front()};
    const auto push = [&](Point<double> point) {
        if (out.back() != point) out.push_back(point);
    };

    for (std::size_t i = 0; i + 1 < line.size(); ++i) {
        const auto& start = line[i];
        const auto& end = line[i + 1];
        const double dirX = end.x - start.x;
        const double dirY = end.y - start.y;
        if (dirX == 0 && dirY == 0) continue;

        double x = start.x;
        double y = start.y;
        // Walk to whichever cell boundary the segment meets first, until none lies before its end.
        while (true) {
            const double boundaryX = dirX > 0 ? (std::floor(x / cellSize) + 1) * cellSize
                                              : (std::ceil(x / cellSize) - 1) * cellSize;
            const double boundaryY = dirY > 0 ? (std::floor(y / cellSize) + 1) * cellSize
                                              : (std::ceil(y / cellSize) - 1) * cellSize;
            const double toBoundaryX = std::abs(x - boundaryX);
            const double toBoundaryY = std::abs(y - boundaryY);
            const double toEndX = std::abs(x - end.x);
            const double toEndY = std::abs(y - end.y);
            const double fractionX = dirX != 0 ? toBoundaryX / std::abs(dirX) : std::numeric_limits<double>::infinity();
            const double fractionY = dirY != 0 ? toBoundaryY / std::abs(dirY) : std::numeric_limits<double>::infinity();

            if ((toEndX <= toBoundaryX || dirX == 0) && (toEndY <= toBoundaryY || dirY == 0)) break;

            if ((fractionX < fractionY && dirX != 0) || dirY == 0) {
                x = boundaryX;
                y = y + dirY * fractionX;
                push({x, std::round(y)});
            } else {
                x = x + dirX * fractionY;
                y = boundaryY;
                push({std::round(x), y});
            }
        }
        push(end);
    }
    return out;
}

} // namespace util
} // namespace mln
