#include <mln/tile/geometry_tile_data.hpp>
#include <mln/tile/tile_id.hpp>
#include <mln/math/angles.hpp>
#include <mln/math/clamp.hpp>
#include <mln/util/instrumentation.hpp>
#include <mln/util/logging.hpp>
#include <mln/util/math.hpp>

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4005)
#endif

#include <mapbox/geometry/wagyu/wagyu.hpp>

#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <algorithm>
#include <array>
#include <limits>
#include <mutex>
#include <numbers>

using namespace std::numbers;

namespace mln {
namespace {

double signedArea(const GeometryCoordinates& ring) {
    double sum = 0;

    for (std::size_t i = 0, len = ring.size(), j = len - 1; i < len; j = i++) {
        const GeometryCoordinate& p1 = ring[i];
        const GeometryCoordinate& p2 = ring[j];
        sum += (p2.x - p1.x) * (p1.y + p2.y);
    }

    return sum;
}

LinearRing<int32_t> toWagyuPath(const GeometryCoordinates& ring) {
    MLN_TRACE_FUNC();

    LinearRing<int32_t> result;
    result.reserve(ring.size());
    for (const auto& p : ring) {
        result.emplace_back(p.x, p.y);
    }
    return result;
}

GeometryCollection toGeometryCollection(MultiPolygon<int16_t>&& multipolygon) {
    MLN_TRACE_FUNC();

    GeometryCollection result;
    for (auto& polygon : multipolygon) {
        for (auto& ring : polygon) {
            result.emplace_back(std::move(ring));
        }
    }
    return result;
}
} // namespace

GeometryCollection fixupPolygons(const GeometryCollection& rings) {
    MLN_TRACE_FUNC();

    using namespace mapbox::geometry::wagyu;

    wagyu<int32_t> clipper;

    for (const auto& ring : rings) {
        clipper.add_ring(toWagyuPath(ring));
    }

    MultiPolygon<int16_t> multipolygon;
    clipper.execute(clip_type_union, multipolygon, fill_type_even_odd, fill_type_even_odd);

    return toGeometryCollection(std::move(multipolygon));
}

std::vector<GeometryCollection> classifyRings(const GeometryCollection& rings) {
    MLN_TRACE_FUNC();

    std::vector<GeometryCollection> polygons;

    std::size_t len = rings.size();

    if (len <= 1) {
        polygons.emplace_back(rings.clone());
        return polygons;
    }

    GeometryCollection polygon;
    int8_t ccw = 0;

    for (const auto& ring : rings) {
        double area = signedArea(ring);
        if (area == 0) continue;

        if (ccw == 0) {
            ccw = (area < 0 ? -1 : 1);
        }

        if (ccw == (area < 0 ? -1 : 1) && !polygon.empty()) {
            polygons.emplace_back(std::move(polygon));
            polygon = GeometryCollection();
        }

        polygon.emplace_back(ring);
    }

    if (!polygon.empty()) {
        polygons.emplace_back(std::move(polygon));
    }

    return polygons;
}

void limitHoles(GeometryCollection& polygon, uint32_t maxHoles) {
    MLN_TRACE_FUNC();

    if (polygon.size() > 1 + maxHoles) {
        std::nth_element(
            polygon.begin() + 1, polygon.begin() + 1 + maxHoles, polygon.end(), [](const auto& a, const auto& b) {
                return std::fabs(signedArea(a)) > std::fabs(signedArea(b));
            });
        polygon.resize(1 + maxHoles);
    }
}

Feature::geometry_type convertGeometry(const GeometryTileFeature& geometryTileFeature, const CanonicalTileID& tileID) {
    MLN_TRACE_FUNC();

    const double size = util::EXTENT * std::pow(2, tileID.z);
    const double x0 = util::EXTENT * static_cast<double>(tileID.x);
    const double y0 = util::EXTENT * static_cast<double>(tileID.y);

    auto tileCoordinatesToLatLng = [&](const Point<int16_t>& p) {
        double y2 = 180 - (p.y + y0) * 360 / size;
        return Point<double>((p.x + x0) * 360 / size - 180, std::atan(std::exp(y2 * pi / 180)) * 360.0 / pi - 90.0);
    };

    const GeometryCollection& geometries = geometryTileFeature.getGeometries();

    switch (geometryTileFeature.getType()) {
        case FeatureType::Unknown: {
            assert(false);
            return Point<double>(NAN, NAN);
        }

        case FeatureType::Point: {
            MultiPoint<double> multiPoint;
            for (const auto& p : geometries.at(0)) {
                multiPoint.push_back(tileCoordinatesToLatLng(p));
            }
            if (multiPoint.size() == 1) {
                return multiPoint[0];
            } else {
                return multiPoint;
            }
        }

        case FeatureType::LineString: {
            MultiLineString<double> multiLineString;
            for (const auto& g : geometries) {
                LineString<double> lineString;
                for (const auto& p : g) {
                    lineString.push_back(tileCoordinatesToLatLng(p));
                }
                multiLineString.push_back(std::move(lineString));
            }
            if (multiLineString.size() == 1) {
                return multiLineString[0];
            } else {
                return multiLineString;
            }
        }

        case FeatureType::Polygon: {
            MultiPolygon<double> multiPolygon;
            for (const auto& pg : classifyRings(geometries)) {
                Polygon<double> polygon;
                for (const auto& r : pg) {
                    LinearRing<double> linearRing;
                    for (const auto& p : r) {
                        linearRing.push_back(tileCoordinatesToLatLng(p));
                    }
                    polygon.push_back(std::move(linearRing));
                }
                multiPolygon.push_back(std::move(polygon));
            }
            if (multiPolygon.size() == 1) {
                return multiPolygon[0];
            } else {
                return multiPolygon;
            }
        }
    }

    // Unreachable, but placate GCC.
    return Point<double>();
}

GeometryCollection convertGeometry(const Feature::geometry_type& geometryTileFeature, const CanonicalTileID& tileID) {
    MLN_TRACE_FUNC();

    const double size = util::EXTENT * std::pow(2, tileID.z);
    const double x0 = util::EXTENT * static_cast<double>(tileID.x);
    const double y0 = util::EXTENT * static_cast<double>(tileID.y);

    auto latLonToTileCoodinates = [&](const Point<double>& c) {
        Point<int16_t> p;

        auto x = (c.x + 180.0) * size / 360.0 - x0;
        p.x = int16_t(util::clamp<int64_t>(
            static_cast<int16_t>(x), std::numeric_limits<int16_t>::min(), std::numeric_limits<int16_t>::max()));

        auto y = (180 - (std::log(std::tan((c.y + 90) * pi / 360.0)) * 180 / pi)) * size / 360 - y0;
        p.y = int16_t(util::clamp<int64_t>(
            static_cast<int16_t>(y), std::numeric_limits<int16_t>::min(), std::numeric_limits<int16_t>::max()));

        return p;
    };

    return geometryTileFeature.match(
        [&](const Point<double>& point) -> GeometryCollection { return {{latLonToTileCoodinates(point)}}; },
        [&](const MultiPoint<double>& points) -> GeometryCollection {
            MultiPoint<int16_t> result;
            result.reserve(points.size());
            for (const auto& p : points) {
                result.emplace_back(latLonToTileCoodinates(p));
            }
            return {std::move(result)};
        },
        [&](const LineString<double>& lineString) -> GeometryCollection {
            LineString<int16_t> result;
            result.reserve(lineString.size());
            for (const auto& p : lineString) {
                result.emplace_back(latLonToTileCoodinates(p));
            }
            return {std::move(result)};
        },
        [&](const MultiLineString<double>& lineStrings) -> GeometryCollection {
            GeometryCollection result;
            result.reserve(lineStrings.size());
            for (const auto& line : lineStrings) {
                LineString<int16_t> temp;
                temp.reserve(line.size());
                for (const auto& p : line) {
                    temp.emplace_back(latLonToTileCoodinates(p));
                }
                result.emplace_back(temp);
            }
            return result;
        },
        [&](const Polygon<double>& polygon) -> GeometryCollection {
            GeometryCollection result;
            result.reserve(polygon.size());
            for (const auto& ring : polygon) {
                LinearRing<int16_t> temp;
                temp.reserve(ring.size());
                for (const auto& p : ring) {
                    temp.emplace_back(latLonToTileCoodinates(p));
                }
                result.emplace_back(temp);
            }
            return result;
        },
        [&](const MultiPolygon<double>& polygons) -> GeometryCollection {
            GeometryCollection result;
            result.reserve(polygons.size());
            for (const auto& pg : polygons) {
                for (const auto& r : pg) {
                    LinearRing<int16_t> ring;
                    ring.reserve(r.size());
                    for (const auto& p : r) {
                        ring.emplace_back(latLonToTileCoodinates(p));
                    }
                    result.emplace_back(ring);
                }
            }
            return result;
        },
        [](const auto&) -> GeometryCollection { return GeometryCollection(); });
}

Feature convertFeature(const GeometryTileFeature& geometryTileFeature, const CanonicalTileID& tileID) {
    MLN_TRACE_FUNC();

    Feature feature{convertGeometry(geometryTileFeature, tileID)};
    feature.properties = geometryTileFeature.getProperties();
    feature.id = geometryTileFeature.getID();
    return feature;
}

const PropertyMap& GeometryTileFeature::getProperties() const {
    static const PropertyMap dummy;
    return dummy;
}

const GeometryCollection& GeometryTileFeature::getGeometries() const {
    static const GeometryCollection dummy;
    return dummy;
}

namespace {

// GL JS's earth radius, which its metre conversions use.
constexpr double EARTH_RADIUS_GL_JS = 6371008.8;

// Cosine of the sharpest turn between two walls still shaded as one curved surface.
const double SMOOTH_WALL_MIN_DOT = std::cos(35.0 * pi / 180.0);

// How many times longer than its neighbour a wall has to be to keep its own normal where they meet.
constexpr double LONG_WALL_RATIO = 2.0;

Point<double> rotateAround(const Point<double>& p, double angle, const Point<double>& center) {
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    return {center.x + c * (p.x - center.x) - s * (p.y - center.y),
            center.y + s * (p.x - center.x) + c * (p.y - center.y)};
}

// Rounds half up, as JavaScript's Math.round does.
int16_t roundToGrid(double value) {
    return static_cast<int16_t>(std::floor(value + 0.5));
}

void appendRoundCorner(std::vector<Point<double>>& ring,
                       const Point<double>& previous,
                       const Point<double>& current,
                       const Point<double>& next,
                       double distance) {
    Point<double> ua = previous - current;
    Point<double> ub = next - current;
    const double lenA = util::mag(ua);
    const double lenB = util::mag(ub);
    if (lenA < 1e-6 || lenB < 1e-6) {
        ring.push_back(current);
        return;
    }
    ua = ua / lenA;
    ub = ub / lenB;

    const double dot = ua.x * ub.x + ua.y * ub.y;
    if (std::abs(dot) > std::cos(5.0 * pi / 180.0)) {
        ring.push_back(current);
        return;
    }

    constexpr double maxEdgeLenPercent = 0.2;
    const double r = std::min({distance, lenA * maxEdgeLenPercent, lenB * maxEdgeLenPercent});
    const Point<double> tangentA = current + ua * r;
    const Point<double> tangentB = current + ub * r;

    const double cosHalfTheta = std::sqrt((1 + dot) / 2);
    const Point<double> center = current + util::unit(ua + ub) * (r / cosHalfTheta);

    const Point<double> a = tangentA - center;
    const Point<double> b = tangentB - center;
    const double sweepAngle = std::atan2(a.x * b.y - a.y * b.x, a.x * b.x + a.y * b.y);

    const int segments = std::max(2, static_cast<int>(std::ceil(std::abs(sweepAngle) / (pi / 6) - 1e-6)));
    for (int s = 0; s <= segments; ++s) {
        ring.push_back(rotateAround(tangentA, sweepAngle * s / segments, center));
    }
}

GeometryCoordinates snapToIntegerGrid(const std::vector<Point<double>>& ring) {
    GeometryCoordinates snapped;
    snapped.reserve(ring.size());
    for (const auto& p : ring) {
        const GeometryCoordinate point{roundToGrid(p.x), roundToGrid(p.y)};
        if (snapped.empty() || snapped.back() != point) {
            snapped.push_back(point);
        }
    }
    while (snapped.size() > 1 && snapped.front() == snapped.back()) {
        snapped.pop_back();
    }
    return snapped;
}

GeometryCoordinates roundRing(const GeometryCoordinates& ring, double distance) {
    if (ring.size() < 3) {
        return ring;
    }
    const bool isClosed = ring.front() == ring.back();
    const std::size_t vertexCount = isClosed ? ring.size() - 1 : ring.size();
    if (vertexCount < 3) {
        return ring;
    }

    std::vector<Point<double>> rounded;
    bool previousIsBoundary = isBoundaryEdge(ring[vertexCount - 1], ring[0]);
    for (std::size_t i = 0; i < vertexCount; ++i) {
        const auto& previous = ring[(i + vertexCount - 1) % vertexCount];
        const auto& current = ring[i];
        const auto& next = ring[(i + 1) % vertexCount];
        const bool nextIsBoundary = isBoundaryEdge(current, next);

        if (previousIsBoundary || nextIsBoundary) {
            rounded.push_back(convertPoint<double>(current));
        } else {
            appendRoundCorner(rounded,
                              convertPoint<double>(previous),
                              convertPoint<double>(current),
                              convertPoint<double>(next),
                              distance);
        }
        previousIsBoundary = nextIsBoundary;
    }

    GeometryCoordinates snapped = snapToIntegerGrid(rounded);
    if (snapped.size() < 3) {
        return ring;
    }
    if (isClosed) {
        snapped.push_back(snapped.front());
    }
    return snapped;
}

Point<double> smoothNormal(const Point<double>& perp, const std::optional<Point<double>>& neighbour) {
    if (!neighbour) {
        return util::unit(perp);
    }
    const double length = util::mag(perp);
    const double neighbourLength = util::mag(*neighbour);
    const bool isSharpTurn = perp.x * neighbour->x + perp.y * neighbour->y <
                             SMOOTH_WALL_MIN_DOT * length * neighbourLength;
    if (isSharpTurn || length >= LONG_WALL_RATIO * neighbourLength) {
        return util::unit(perp);
    }
    if (neighbourLength >= LONG_WALL_RATIO * length) {
        return util::unit(*neighbour);
    }
    return util::unit(perp + *neighbour);
}

} // namespace

namespace {

struct CoordinateRange {
    int32_t min;
    int32_t max;

    bool contains(int32_t x, int32_t y) const { return x >= min && x <= max && y >= min && y <= max; }
    GeometryCoordinate clamp(const Point<int32_t>& p) const {
        return {static_cast<int16_t>(util::clamp(p.x, min, max)), static_cast<int16_t>(util::clamp(p.y, min, max))};
    }
};

constexpr CoordinateRange LINE_RANGE{-(1 << 14), (1 << 14) - 1};
constexpr CoordinateRange INT16_RANGE{std::numeric_limits<int16_t>::min(), std::numeric_limits<int16_t>::max()};

// Liang-Barsky against the line range, with the cut points rounded back onto the integer grid.
std::optional<std::pair<GeometryCoordinate, GeometryCoordinate>> clipSegment(const Point<int32_t>& a,
                                                                             const Point<int32_t>& b) {
    const auto& range = LINE_RANGE;
    if (range.contains(a.x, a.y) && range.contains(b.x, b.y)) {
        return std::pair{range.clamp(a), range.clamp(b)};
    }
    const double dx = static_cast<double>(b.x) - a.x;
    const double dy = static_cast<double>(b.y) - a.y;
    const std::array<std::pair<double, double>, 4> edges{{{-dx, static_cast<double>(a.x) - range.min},
                                                          {dx, static_cast<double>(range.max) - a.x},
                                                          {-dy, static_cast<double>(a.y) - range.min},
                                                          {dy, static_cast<double>(range.max) - a.y}}};
    double t0 = 0;
    double t1 = 1;
    for (const auto& [p, q] : edges) {
        if (p == 0) {
            if (q < 0) return std::nullopt;
            continue;
        }
        const double t = q / p;
        if (p < 0) {
            t0 = std::max(t0, t);
        } else {
            t1 = std::min(t1, t);
        }
        if (t0 > t1) return std::nullopt;
    }
    const auto at = [&](double t) {
        if (t == 0) return range.clamp(a);
        if (t == 1) return range.clamp(b);
        return range.clamp({static_cast<int32_t>(std::floor(a.x + dx * t + 0.5)),
                            static_cast<int32_t>(std::floor(a.y + dy * t + 0.5))});
    };
    return std::pair{at(t0), at(t1)};
}

} // namespace

GeometryCollection fitToCoordinateRange(const WideGeometryCollection& geometry, FeatureType type) {
    GeometryCollection result;
    if (type == FeatureType::LineString) {
        for (const auto& line : geometry) {
            GeometryCoordinates part;
            for (std::size_t i = 0; i + 1 < line.size(); ++i) {
                const auto segment = clipSegment(line[i], line[i + 1]);
                if (!segment) continue;
                if (part.empty() || part.back() != segment->first) {
                    if (part.size() > 1) result.push_back(std::move(part));
                    part = {segment->first};
                }
                part.push_back(segment->second);
            }
            if (part.size() > 1) result.push_back(std::move(part));
        }
        return result;
    }

    bool clamped = false;
    for (const auto& ring : geometry) {
        GeometryCoordinates coordinates;
        coordinates.reserve(ring.size());
        for (const auto& p : ring) {
            clamped |= !INT16_RANGE.contains(p.x, p.y);
            coordinates.push_back(INT16_RANGE.clamp(p));
        }
        result.push_back(std::move(coordinates));
    }
    if (clamped) {
        static std::once_flag warned;
        std::call_once(warned, [] {
            Log::Warning(Event::ParseTile, "Geometry exceeds allowed extent, reduce your vector tile buffer size");
        });
    }
    return result;
}

GeometryCollection fitToCoordinateRange(GeometryCollection&& geometry, FeatureType type) {
    const bool inRange = type != FeatureType::LineString || std::ranges::all_of(geometry, [](const auto& line) {
                             return std::ranges::all_of(line,
                                                        [](const auto& p) { return LINE_RANGE.contains(p.x, p.y); });
                         });
    if (inRange) {
        return std::move(geometry);
    }
    WideGeometryCollection wide;
    for (const auto& line : geometry) {
        auto& wideLine = wide.emplace_back();
        wideLine.reserve(line.size());
        for (const auto& p : line) {
            wideLine.emplace_back(p.x, p.y);
        }
    }
    return fitToCoordinateRange(wide, type);
}

double tileUnitsForMeters(double meters, const CanonicalTileID& canonical) {
    const double worldSize = std::pow(2.0, canonical.z);
    const double y = (canonical.y + 0.5) / worldSize;
    const double latitude = 360.0 / pi * std::atan(std::exp((180.0 - y * 360.0) * pi / 180.0)) - 90.0;
    const double meterInMercator = 1.0 / (2.0 * pi * EARTH_RADIUS_GL_JS) / std::cos(latitude * pi / 180.0);
    return meters * meterInMercator * worldSize * util::EXTENT;
}

double effectiveRoundedCornerDistance(double tileDistance, uint32_t overscaling) {
    // Below ~1.1 CSS px (18 tile units at EXTENT=8192), a 90° corner fillet's sagitta is <0.47 CSS px (sub-pixel)
    // while quadrupling building vertex and paint-binder memory on dense z14-z15 city tiles.
    constexpr double minScreenUnits = 18.0;
    if (tileDistance <= 0 || tileDistance * static_cast<double>(overscaling) < minScreenUnits) {
        return 0.0;
    }
    return tileDistance;
}

bool isBoundaryEdge(const GeometryCoordinate& a, const GeometryCoordinate& b) {
    return (a.x == b.x && (a.x < 0 || a.x > util::EXTENT)) || (a.y == b.y && (a.y < 0 || a.y > util::EXTENT));
}

bool isEntirelyOutside(const GeometryCoordinates& ring) {
    const auto all = [&](auto&& predicate) {
        return std::ranges::all_of(ring, predicate);
    };
    return all([](const auto& p) { return p.x < 0; }) || all([](const auto& p) { return p.x > util::EXTENT; }) ||
           all([](const auto& p) { return p.y < 0; }) || all([](const auto& p) { return p.y > util::EXTENT; });
}

GeometryCollection roundPolygonCorners(const GeometryCollection& polygon, double distance) {
    if (distance <= 0) {
        return polygon.clone();
    }
    GeometryCollection rounded;
    rounded.reserve(polygon.size());
    for (const auto& ring : polygon) {
        rounded.push_back(roundRing(ring, distance));
    }
    return rounded;
}

std::vector<std::optional<WallNormals>> roundedWallNormals(const GeometryCoordinates& ring) {
    std::vector<std::optional<Point<double>>> perps{std::nullopt};
    for (std::size_t p = 1; p < ring.size(); ++p) {
        const Point<double> edge = convertPoint<double>(ring[p]) - convertPoint<double>(ring[p - 1]);
        const bool isWall = !isBoundaryEdge(ring[p], ring[p - 1]) && (edge.x != 0 || edge.y != 0);
        perps.push_back(isWall ? std::optional(util::perp(edge)) : std::nullopt);
    }

    std::vector<std::optional<WallNormals>> normals{std::nullopt};
    if (ring.empty()) {
        return normals;
    }
    const std::size_t last = ring.size() - 1;
    const bool isClosed = last > 1 && ring.front() == ring[last];
    for (std::size_t p = 1; p <= last; ++p) {
        const auto& perp = perps[p];
        if (!perp) {
            normals.emplace_back(std::nullopt);
            continue;
        }
        const auto previous = isClosed && p == 1 ? perps[last] : perps[p - 1];
        const auto next = isClosed && p == last ? perps[1] : (p < last ? perps[p + 1] : std::nullopt);
        normals.emplace_back(WallNormals{smoothNormal(*perp, previous), smoothNormal(*perp, next)});
    }
    return normals;
}

} // namespace mln
