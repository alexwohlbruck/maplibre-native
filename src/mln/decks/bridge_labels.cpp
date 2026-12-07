#include <mln/decks/bridge_labels.hpp>

#include <mln/decks/deck_geometry.hpp>
#include <mln/decks/footprints.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <memory>
#include <numbers>
#include <unordered_map>
#include <unordered_set>

namespace mln {
namespace decks {

namespace {

constexpr double inf = std::numeric_limits<double>::infinity();
constexpr double earthRadius = 6371000;
constexpr double metersPerDegree = 111320;

/// Metres to either side a deck is looked for under a line drawn between its carriageways, nearest first.
constexpr std::array<double, 3> sideReach = {4, 8, 12};
/// Metres either side of a raised stretch the flat labels are left out.
constexpr double clipHalfWidth = 8;
/// Metres from a bridge's line a line riding it may lie, and how far its heading may turn from the bridge's.
constexpr double rideReach = 6;
constexpr double rideAligned = 0.9;
/// Degrees per grid cell the bridge segments are indexed by.
constexpr double cell = 0.0005;

/// Whether a number is JavaScript-falsy.
bool falsy(double v) {
    return v == 0 || std::isnan(v);
}

/// JavaScript's `Math.round`: halves toward positive infinity.
double jsRound(double x) {
    const double f = std::floor(x);
    return x - f >= 0.5 ? f + 1 : f;
}

double radians(double degrees) {
    return std::fmod(degrees, 360.0) * std::numbers::pi / 180;
}

/// The web's `haversineMeters` (turf's `distance` in radians times the earth's radius).
double haversineMeters(double lat1, double lng1, double lat2, double lng2) {
    const double dLat = radians(lat2 - lat1);
    const double dLon = radians(lng2 - lng1);
    const double a = std::pow(std::sin(dLat / 2), 2) +
                     std::pow(std::sin(dLon / 2), 2) * std::cos(radians(lat1)) * std::cos(radians(lat2));
    return 2 * std::atan2(std::sqrt(a), std::sqrt(1 - a)) * earthRadius;
}

double cosDegrees(double degrees) {
    return std::cos((degrees * std::numbers::pi) / 180);
}

template <typename Points>
Box boxOf(const Points& points) {
    Box box{inf, inf, -inf, -inf};
    for (const auto& p : points) {
        const double x = p.x;
        const double y = p.y;
        box = {std::min(box[0], x), std::min(box[1], y), std::max(box[2], x), std::max(box[3], y)};
    }
    return box;
}

Box boxOf(const std::vector<LngLat>& points) {
    Box box{inf, inf, -inf, -inf};
    for (const auto& [x, y] : points) {
        box = {std::min(box[0], x), std::min(box[1], y), std::max(box[2], x), std::max(box[3], y)};
    }
    return box;
}

bool overlaps(const Box& a, const Box& b) {
    return a[0] <= b[2] && b[0] <= a[2] && a[1] <= b[3] && b[1] <= a[3];
}

int64_t cellKey(double cx, double cy) {
    return static_cast<int64_t>(cx) * 1000000 + static_cast<int64_t>(cy);
}

/// The deck under a point, or failing that the nearest one to either side of its heading.
std::optional<double> surfaceBeside(const SurfaceAt& surfaceAt, const LngLat& p, const LngLat& heading) {
    const auto [lng, lat] = p;
    if (const auto under = surfaceAt(lng, lat)) return under;
    const double k = cosDegrees(lat);
    const double hypot = std::hypot(heading[0] * k, heading[1]);
    const double length = falsy(hypot) ? 1 : hypot;
    const double nx = -heading[1] / length / k;
    const double ny = (heading[0] * k) / length;
    for (const double metres : sideReach) {
        const double d = metres / metersPerDegree;
        const auto left = surfaceAt(lng + nx * d, lat + ny * d);
        const auto right = surfaceAt(lng - nx * d, lat - ny * d);
        if (left && right) return std::isnan(*left) || std::isnan(*right) ? std::nan("") : std::max(*left, *right);
        if (left || right) return left ? left : right;
    }
    return std::nullopt;
}

void appendNumber(std::string& out, double v) {
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.17g", v);
    out += buffer;
}

void appendValue(std::string& out, const mapbox::feature::value& value) {
    value.match([&](const mapbox::feature::null_value_t&) { out += "n"; },
                [&](bool b) { out += b ? "t" : "f"; },
                [&](uint64_t n) { appendNumber(out, static_cast<double>(n)); },
                [&](int64_t n) { appendNumber(out, static_cast<double>(n)); },
                [&](double n) { appendNumber(out, n); },
                [&](const std::string& s) {
                    out += "s" + std::to_string(s.size()) + ":";
                    out += s;
                },
                [&](const std::vector<mapbox::feature::value>& array) {
                    out += "[";
                    for (const auto& item : array) {
                        appendValue(out, item);
                        out += ",";
                    }
                    out += "]";
                },
                [&](const std::unordered_map<std::string, mapbox::feature::value>& object) {
                    const std::map<std::string, const mapbox::feature::value*> sorted = [&] {
                        std::map<std::string, const mapbox::feature::value*> m;
                        for (const auto& [key, item] : object) m.emplace(key, &item);
                        return m;
                    }();
                    out += "{";
                    for (const auto& [key, item] : sorted) {
                        out += std::to_string(key.size()) + ":" + key + "=";
                        appendValue(out, *item);
                        out += ",";
                    }
                    out += "}";
                });
}

/// A key equal for features with the same properties and line.
std::string dedupeKey(const mapbox::feature::property_map& properties, const std::vector<LngLat>& line) {
    std::string key;
    appendValue(key, mapbox::feature::value(properties));
    key += "|";
    for (const auto& [x, y] : line) {
        appendNumber(key, x);
        key += ",";
        appendNumber(key, y);
        key += ",";
    }
    return key;
}

} // namespace

std::string raisedSource(std::string_view sourceLayer) {
    return "bridge-labels:" + std::string(sourceLayer);
}

std::string raisedLayerId(std::string_view id) {
    return std::string(id) + ":raised";
}

std::vector<std::vector<Sample>> deckStretches(const std::vector<LngLat>& line,
                                               const SurfaceAt& surfaceAt,
                                               double step,
                                               const Rides& rides) {
    std::vector<std::vector<Sample>> stretches;
    std::vector<Sample> current;
    const auto take = [&](double lng, double lat, const LngLat& heading) {
        const auto height = rides({lng, lat}, heading) ? surfaceBeside(surfaceAt, {lng, lat}, heading) : std::nullopt;
        if (height) {
            current.push_back({lng, lat, *height});
            return;
        }
        if (current.size() > 1) stretches.push_back(std::move(current));
        current.clear();
    };
    for (std::size_t i = 0; i < line.size(); i++) {
        const auto [lng, lat] = line[i];
        if (i + 1 == line.size()) {
            const auto& previous = line[i == 0 ? 0 : i - 1];
            take(lng, lat, {lng - previous[0], lat - previous[1]});
            continue;
        }
        const auto& next = line[i + 1];
        const LngLat heading{next[0] - lng, next[1] - lat};
        const double steps = std::max(1.0, std::ceil(haversineMeters(lat, lng, next[1], next[0]) / step));
        for (double k = 0; k < steps; k++) {
            take(lng + (heading[0] * k) / steps, lat + (heading[1] * k) / steps, heading);
        }
    }
    if (current.size() > 1) stretches.push_back(std::move(current));
    return stretches;
}

std::string encodeProfile(const std::vector<Sample>& samples) {
    std::string out;
    int64_t x = 0;
    int64_t y = 0;
    for (const auto& [lng, lat, height] : samples) {
        const auto nx = static_cast<int64_t>(jsRound(lng * 1e7));
        const auto ny = static_cast<int64_t>(jsRound(lat * 1e7));
        if (!out.empty()) out += ",";
        out += std::to_string(nx - x) + "," + std::to_string(ny - y) + "," +
               std::to_string(static_cast<int64_t>(jsRound(height * 10)));
        x = nx;
        y = ny;
    }
    return out;
}

std::vector<std::vector<LngLat>> lines(const mapbox::geometry::geometry<double>& geometry) {
    const auto lineOf = [](const mapbox::geometry::line_string<double>& l) {
        std::vector<LngLat> out;
        out.reserve(l.size());
        for (const auto& p : l) out.push_back({p.x, p.y});
        return out;
    };
    if (geometry.is<mapbox::geometry::line_string<double>>()) {
        return {lineOf(geometry.get<mapbox::geometry::line_string<double>>())};
    }
    std::vector<std::vector<LngLat>> out;
    if (geometry.is<mapbox::geometry::multi_line_string<double>>()) {
        for (const auto& line : geometry.get<mapbox::geometry::multi_line_string<double>>())
            out.push_back(lineOf(line));
    }
    return out;
}

Rides ridesBridges(const std::vector<std::vector<LngLat>>& bridges) {
    using Segment = std::array<LngLat, 2>;
    auto cells = std::make_shared<std::unordered_map<int64_t, std::vector<Segment>>>();
    for (const auto& line : bridges) {
        for (std::size_t i = 1; i < line.size(); i++) {
            const auto& a = line[i - 1];
            const auto& b = line[i];
            const auto [w, s, e, n] = boxOf(std::vector<LngLat>{a, b});
            for (double cx = std::floor(w / cell); cx <= std::floor(e / cell); cx++) {
                for (double cy = std::floor(s / cell); cy <= std::floor(n / cell); cy++) {
                    (*cells)[cellKey(cx, cy)].push_back({a, b});
                }
            }
        }
    }
    return [cells](const LngLat& p, const LngLat& heading) {
        const auto [lng, lat] = p;
        const double k = cosDegrees(lat);
        const double hx = heading[0] * k;
        const double hy = heading[1];
        const double hl = std::hypot(hx, hy);
        const double reach = rideReach / metersPerDegree;
        for (double cx = std::floor((lng - reach / k) / cell); cx <= std::floor((lng + reach / k) / cell); cx++) {
            for (double cy = std::floor((lat - reach) / cell); cy <= std::floor((lat + reach) / cell); cy++) {
                const auto found = cells->find(cellKey(cx, cy));
                if (found == cells->end()) continue;
                for (const auto& [a, b] : found->second) {
                    const double dx = (b[0] - a[0]) * k;
                    const double dy = b[1] - a[1];
                    const double length2 = dx * dx + dy * dy;
                    if (falsy(length2)) continue;
                    const double px = (lng - a[0]) * k;
                    const double py = lat - a[1];
                    const double t = std::max(0.0, std::min(1.0, (px * dx + py * dy) / length2));
                    if (std::hypot(px - dx * t, py - dy * t) > reach) continue;
                    if (falsy(hl) || std::abs(hx * dx + hy * dy) / (hl * std::sqrt(length2)) >= rideAligned) {
                        return true;
                    }
                }
            }
        }
        return false;
    };
}

DeckReach deckReach(const mapbox::geometry::multi_polygon<double>& footprints) {
    auto cells = std::make_shared<std::unordered_set<int64_t>>();
    const double reach = (sideReach.back() + clipHalfWidth) / metersPerDegree;
    const auto mark = [&](const std::vector<mapbox::geometry::point<double>>& points) {
        const auto [w, s, e, n] = boxOf(points);
        const double k = cosDegrees(s);
        for (double cx = std::floor((w - reach / k) / cell); cx <= std::floor((e + reach / k) / cell); cx++) {
            for (double cy = std::floor((s - reach) / cell); cy <= std::floor((n + reach) / cell); cy++) {
                cells->insert(cellKey(cx, cy));
            }
        }
    };
    const auto along =
        [](const mapbox::geometry::point<double>& from, const mapbox::geometry::point<double>& to, double t) {
            return mapbox::geometry::point<double>{from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t};
        };
    static const mapbox::geometry::linear_ring<double> noRing;
    const auto firstRing = [](const mapbox::geometry::polygon<double>& polygon) -> const auto& {
        return polygon.empty() ? noRing : polygon[0];
    };
    for (const auto& polygon : footprints) {
        const auto& ring = firstRing(polygon);
        const auto sides = static_cast<int64_t>(ring.size()) - 1;
        if (sides % 2) {
            mark(ring);
            continue;
        }
        for (int64_t i = 0; i + 1 < sides / 2; i++) {
            const auto& a = ring[i];
            const auto& b = ring[i + 1];
            const auto& c = ring[sides - 1 - i];
            const auto& d = ring[sides - 2 - i];
            const double steps = std::max(1.0, std::ceil(std::hypot(b.x - a.x, b.y - a.y) / (cell / 2)));
            for (double k = 0; k < steps; k++) {
                mark({along(a, b, k / steps),
                      along(a, b, (k + 1) / steps),
                      along(c, d, k / steps),
                      along(c, d, (k + 1) / steps)});
            }
        }
    }
    DeckReach out;
    out.boxes.reserve(footprints.size());
    for (const auto& polygon : footprints) out.boxes.push_back(boxOf(firstRing(polygon)));
    out.near = [cells](double lng, double lat) {
        return cells->contains(cellKey(std::floor(lng / cell), std::floor(lat / cell)));
    };
    return out;
}

std::vector<Feature> raisedLabelFeatures(std::span<const Feature> features,
                                         const DeckReach& decks,
                                         const SurfaceAt& surfaceAt,
                                         const Rides& rides) {
    const Rides reached = [&](const LngLat& p, const LngLat& heading) {
        return decks.near(p[0], p[1]) && rides(p, heading);
    };
    std::unordered_set<std::string> seen;
    std::vector<Feature> out;
    for (const auto& feature : features) {
        for (const auto& line : lines(feature.geometry)) {
            if (line.size() < 2) continue;
            const auto box = boxOf(line);
            if (std::none_of(
                    decks.boxes.begin(), decks.boxes.end(), [&](const Box& deck) { return overlaps(deck, box); })) {
                continue;
            }
            if (!seen.insert(dedupeKey(feature.properties, line)).second) continue;
            for (const auto& stretch : deckStretches(line, surfaceAt, sampleStep, reached)) {
                mapbox::geometry::line_string<double> geometry;
                geometry.reserve(stretch.size());
                for (const auto& [lng, lat, height] : stretch) geometry.push_back({lng, lat});
                auto properties = feature.properties;
                properties["elevation"] = encodeProfile(stretch);
                Feature raised{std::move(geometry)};
                raised.properties = std::move(properties);
                out.push_back(std::move(raised));
            }
        }
    }
    return out;
}

RaisedLabels raisedTileLabels(std::span<const Feature> roads,
                              std::span<const Feature> names,
                              const DeckReach& decks,
                              const SurfaceAt& surfaceAt) {
    std::vector<Feature> bridges;
    std::vector<std::vector<LngLat>> bridgeLines;
    for (const auto& road : roads) {
        const auto brunnel = road.properties.find("brunnel");
        if (brunnel == road.properties.end() || !brunnel->second.is<std::string>() ||
            brunnel->second.get<std::string>() != "bridge") {
            continue;
        }
        bridges.push_back(road);
        for (auto& line : lines(road.geometry)) bridgeLines.push_back(std::move(line));
    }
    return {.transportation = raisedLabelFeatures(bridges, decks, surfaceAt),
            .transportationName = raisedLabelFeatures(names, decks, surfaceAt, ridesBridges(bridgeLines))};
}

mapbox::geometry::multi_polygon<double> stretchFootprints(std::span<const Feature> stretches) {
    std::vector<DeckLine> decks;
    decks.reserve(stretches.size());
    for (const auto& stretch : stretches) {
        DeckLine deck{.points = {}, .edges = {clipHalfWidth, clipHalfWidth}};
        if (stretch.geometry.is<mapbox::geometry::line_string<double>>()) {
            for (const auto& p : stretch.geometry.get<mapbox::geometry::line_string<double>>()) {
                deck.points.push_back(mercator(p.x, p.y));
            }
        }
        decks.push_back(std::move(deck));
    }
    return deckFootprints(std::span<const DeckLine>(decks));
}

} // namespace decks
} // namespace mln
