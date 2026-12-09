#include <mln/objects/gather.hpp>

#include <mln/objects/vary.hpp>
#include <mln/util/constants.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <tuple>

namespace mln {
namespace objects {

namespace {

constexpr double pi = std::numbers::pi;

Point tileMercator(const CanonicalTileID& tile, double px, double py) {
    const double invSize = 1.0 / (util::EXTENT * std::pow(2.0, tile.z));
    const double x0 = util::EXTENT * static_cast<double>(tile.x);
    const double y0 = util::EXTENT * static_cast<double>(tile.y);
    return {(px + x0) * invSize, (py + y0) * invSize};
}

/// A tile point in lng/lat, as GL JS's `toGeoJSON` works it out.
LngLat tileLngLat(const CanonicalTileID& tile, const GeometryCoordinate& p) {
    const double size = util::EXTENT * std::pow(2.0, tile.z);
    const double x0 = util::EXTENT * static_cast<double>(tile.x);
    const double y0 = util::EXTENT * static_cast<double>(tile.y);
    const double y2 = p.y + y0;
    return {(p.x + x0) * 360 / size - 180, 360 / pi * std::atan(std::exp((180 - y2 * 360 / size) * pi / 180)) - 90};
}

LngLat tileLngLat(const CanonicalTileID& tile, double px, double py) {
    const double size = util::EXTENT * std::pow(2.0, tile.z);
    const double x0 = util::EXTENT * static_cast<double>(tile.x);
    const double y0 = util::EXTENT * static_cast<double>(tile.y);
    const double y2 = py + y0;
    return {(px + x0) * 360 / size - 180, 360 / pi * std::atan(std::exp((180 - y2 * 360 / size) * pi / 180)) - 90};
}

using Pt = std::array<double, 2>;

/// GL JS's `clipLineInternal`: a line or ring cut between two axis-parallel lines.
std::vector<std::vector<Pt>> clipLine(const std::vector<Pt>& line, double start, double end, int axis, bool polygon) {
    const auto cut = [&](const Pt& p1, const Pt& p2, double at) -> Pt {
        if (axis == 0) return {at, p1[1] + (p2[1] - p1[1]) * ((at - p1[0]) / (p2[0] - p1[0]))};
        return {p1[0] + (p2[0] - p1[0]) * ((at - p1[1]) / (p2[1] - p1[1])), at};
    };
    std::vector<Pt> slice;
    std::vector<std::vector<Pt>> out;
    if (line.empty()) return out;
    for (std::size_t i = 0; i + 1 < line.size(); i++) {
        const auto& p1 = line[i];
        const auto& p2 = line[i + 1];
        const double pos1 = p1[axis], pos2 = p2[axis];
        bool exited = false;
        if (pos1 < start) {
            if (pos2 >= start) slice.push_back(cut(p1, p2, start));
        } else if (pos1 > end) {
            if (pos2 <= end) slice.push_back(cut(p1, p2, end));
        } else {
            slice.push_back(p1);
        }
        if (pos2 < start && pos1 >= start) {
            slice.push_back(cut(p1, p2, start));
            exited = true;
        }
        if (pos2 > end && pos1 <= end) {
            slice.push_back(cut(p1, p2, end));
            exited = true;
        }
        if (!polygon && exited) {
            out.push_back(std::move(slice));
            slice = {};
        }
    }
    const double lastPos = line.back()[axis];
    if (lastPos >= start && lastPos <= end) slice.push_back(line.back());
    if (polygon && !slice.empty() && slice.front() != slice.back()) slice.push_back(slice.front());
    if (!slice.empty()) out.push_back(std::move(slice));
    return out;
}

std::vector<std::vector<Pt>> clipAll(const std::vector<std::vector<Pt>>& lines, double lo, double hi, bool polygon) {
    std::vector<std::vector<Pt>> byX, out;
    for (const auto& line : lines) {
        for (auto& piece : clipLine(line, lo, hi, 0, polygon)) byX.push_back(std::move(piece));
    }
    for (const auto& line : byX) {
        for (auto& piece : clipLine(line, lo, hi, 1, polygon)) out.push_back(std::move(piece));
    }
    return out;
}

std::vector<LngLat> toLngLat(const CanonicalTileID& tile, const GeometryCoordinates& points) {
    std::vector<LngLat> out;
    out.reserve(points.size());
    for (const auto& p : points) out.push_back(tileLngLat(tile, p));
    return out;
}

} // namespace

std::optional<std::string> SourceFeature::string(const std::string& key) const {
    const auto v = feature->getValue(key);
    if (!v) return std::nullopt;
    if (const auto* s = v->getString()) return *s;
    return std::nullopt;
}

std::optional<std::string> SourceFeature::id() const {
    const auto id = feature->getID();
    return id.match([](const std::string& v) -> std::optional<std::string> { return v; },
                    [](uint64_t v) -> std::optional<std::string> { return jsString(static_cast<double>(v)); },
                    [](int64_t v) -> std::optional<std::string> { return jsString(static_cast<double>(v)); },
                    [](double v) -> std::optional<std::string> { return jsString(v); },
                    [](const auto&) -> std::optional<std::string> { return std::nullopt; });
}

const std::vector<std::vector<LngLat>>& SourceFeature::lines() const {
    if (!linesRead) {
        std::vector<std::vector<LngLat>> out;
        if (type() != FeatureType::Point) {
            for (const auto& line : feature->getGeometries()) out.push_back(toLngLat(tile, line));
        }
        linesRead = std::make_shared<const std::vector<std::vector<LngLat>>>(std::move(out));
    }
    return *linesRead;
}

std::vector<Ring> SourceFeature::mercatorLines() const {
    std::vector<Ring> out;
    if (type() == FeatureType::Point) return out;
    const double invSize = 1.0 / (util::EXTENT * std::pow(2.0, tile.z));
    const double x0 = util::EXTENT * static_cast<double>(tile.x);
    const double y0 = util::EXTENT * static_cast<double>(tile.y);
    const auto& geometries = feature->getGeometries();
    out.reserve(geometries.size());
    for (const auto& line : geometries) {
        Ring projected;
        projected.reserve(line.size());
        for (const auto& p : line) {
            projected.push_back({(p.x + x0) * invSize, (p.y + y0) * invSize});
        }
        out.push_back(std::move(projected));
    }
    return out;
}

std::optional<Bounds> SourceFeature::featureBounds() const {
    const auto& geometries = feature->getGeometries();
    int32_t minX = std::numeric_limits<int32_t>::max();
    int32_t minY = std::numeric_limits<int32_t>::max();
    int32_t maxX = std::numeric_limits<int32_t>::min();
    int32_t maxY = std::numeric_limits<int32_t>::min();
    bool any = false;
    for (const auto& ring : geometries) {
        for (const auto& p : ring) {
            minX = std::min<int32_t>(minX, p.x);
            minY = std::min<int32_t>(minY, p.y);
            maxX = std::max<int32_t>(maxX, p.x);
            maxY = std::max<int32_t>(maxY, p.y);
            any = true;
        }
    }
    if (!any) return std::nullopt;
    const double invSize = 1.0 / (util::EXTENT * std::pow(2.0, tile.z));
    const double x0 = util::EXTENT * static_cast<double>(tile.x);
    const double y0 = util::EXTENT * static_cast<double>(tile.y);
    return Bounds{(minX + x0) * invSize, (minY + y0) * invSize, (maxX + x0) * invSize, (maxY + y0) * invSize};
}

const std::vector<std::vector<Ring>>& SourceFeature::polygons() const {
    if (polygonsRead) return *polygonsRead;
    std::vector<std::vector<Ring>> out;
    if (type() != FeatureType::Polygon) {
        polygonsRead = std::make_shared<const std::vector<std::vector<Ring>>>();
        return *polygonsRead;
    }
    const double invSize = 1.0 / (util::EXTENT * std::pow(2.0, tile.z));
    const double x0 = util::EXTENT * static_cast<double>(tile.x);
    const double y0 = util::EXTENT * static_cast<double>(tile.y);
    for (const auto& polygon : classifyRings(feature->getGeometries())) {
        std::vector<Ring> rings;
        rings.reserve(polygon.size());
        for (const auto& ring : polygon) {
            Ring projected;
            projected.reserve(ring.size());
            for (const auto& p : ring) {
                projected.push_back({(p.x + x0) * invSize, (p.y + y0) * invSize});
            }
            rings.push_back(std::move(projected));
        }
        out.push_back(std::move(rings));
    }
    polygonsRead = std::make_shared<const std::vector<std::vector<Ring>>>(std::move(out));
    return *polygonsRead;
}

std::vector<std::vector<std::vector<LngLat>>> SourceFeature::lngLatPolygons() const {
    std::vector<std::vector<std::vector<LngLat>>> out;
    if (type() != FeatureType::Polygon) return out;
    for (const auto& polygon : classifyRings(feature->getGeometries())) {
        std::vector<std::vector<LngLat>> rings;
        for (const auto& ring : polygon) rings.push_back(toLngLat(tile, ring));
        out.push_back(std::move(rings));
    }
    return out;
}

std::optional<LngLat> SourceFeature::point() const {
    if (type() != FeatureType::Point) return std::nullopt;
    const auto& geometries = feature->getGeometries();
    if (geometries.empty() || geometries[0].empty()) return std::nullopt;
    return tileLngLat(tile, geometries[0][0]);
}

Bounds SourceFeature::tileBounds() const {
    const double n = std::pow(2.0, tile.z);
    return {tile.x / n, tile.y / n, (tile.x + 1) / n, (tile.y + 1) / n};
}

std::array<double, 4> SourceFeature::tileDegrees() const {
    const double n = std::pow(2.0, tile.z);
    const auto lat = [&](double t) {
        return std::atan(std::sinh(pi * (1 - (2 * t) / n))) * 180 / pi;
    };
    return {(tile.x / n) * 360 - 180, lat(tile.y + 1), ((tile.x + 1) / n) * 360 - 180, lat(tile.y)};
}

namespace {

/// GL JS's `sliceVectorTileLayer` for one feature
std::vector<SourceFeature::Piece> slice(const SourceFeature& f) {
    using Piece = SourceFeature::Piece;
    std::vector<Piece> out;
    const auto boundsOf = [](const CanonicalTileID& id) {
        const double n = std::pow(2.0, id.z);
        return Bounds{id.x / n, id.y / n, (id.x + 1) / n, (id.y + 1) / n};
    };
    const auto degreesOf = [](const CanonicalTileID& id) {
        const double n = std::pow(2.0, id.z);
        const auto lat = [&](double t) {
            return std::atan(std::sinh(pi * (1 - (2 * t) / n))) * 180 / pi;
        };
        return std::array<double, 4>{(id.x / n) * 360 - 180, lat(id.y + 1), ((id.x + 1) / n) * 360 - 180, lat(id.y)};
    };
    if (f.type() == FeatureType::Point) return out;
    if (f.zoom <= f.tile.z) {
        out.push_back({f.tile, f.lines(), f.polygons(), boundsOf(f.tile), degreesOf(f.tile)});
        return out;
    }
    const bool polygon = f.type() == FeatureType::Polygon;
    const auto scale = static_cast<int64_t>(1) << (f.zoom - f.tile.z);
    const double extent = util::EXTENT, buffer = 128;
    std::vector<GeometryCollection> groups;
    if (polygon) {
        groups = classifyRings(f.feature->getGeometries());
    } else {
        for (const auto& line : f.feature->getGeometries()) groups.push_back(GeometryCollection{line});
    }
    double minX = INFINITY, minY = INFINITY, maxX = -INFINITY, maxY = -INFINITY;
    for (const auto& group : groups) {
        for (const auto& ring : group) {
            for (const auto& p : ring) {
                minX = std::min<double>(minX, p.x);
                maxX = std::max<double>(maxX, p.x);
                minY = std::min<double>(minY, p.y);
                maxY = std::max<double>(maxY, p.y);
            }
        }
    }
    const double cell = extent / static_cast<double>(scale);
    const auto range = [&](double lo, double hi) {
        return std::array<int64_t, 2>{std::max<int64_t>(0, static_cast<int64_t>(std::floor((lo - buffer / scale) / cell))),
                                      std::min<int64_t>(scale - 1, static_cast<int64_t>(std::floor((hi + buffer / scale) / cell)))};
    };
    const auto [x0, x1] = range(minX, maxX);
    const auto [y0, y1] = range(minY, maxY);
    for (auto ty = y0; ty <= y1; ty++) {
        for (auto tx = x0; tx <= x1; tx++) {
            const CanonicalTileID sub(
                f.zoom, static_cast<uint32_t>(f.tile.x * scale + tx), static_cast<uint32_t>(f.tile.y * scale + ty));
            const double offsetX = tx * extent, offsetY = ty * extent;
            Piece piece{sub, {}, {}, boundsOf(sub), degreesOf(sub)};
            for (const auto& group : groups) {
                std::vector<std::vector<Pt>> rings;
                for (const auto& ring : group) {
                    std::vector<Pt> moved;
                    moved.reserve(ring.size());
                    for (const auto& p : ring) moved.push_back({p.x * static_cast<double>(scale) - offsetX, p.y * static_cast<double>(scale) - offsetY});
                    rings.push_back(std::move(moved));
                }
                const auto clipped = clipAll(rings, -buffer, extent + buffer, polygon);
                if (clipped.empty()) continue;
                if (polygon) {
                    std::vector<Ring> projected;
                    for (const auto& ring : clipped) {
                        Ring r;
                        r.reserve(ring.size());
                        for (const auto& p : ring) {
                            r.push_back(tileMercator(sub, p[0], p[1]));
                        }
                        projected.push_back(std::move(r));
                    }
                    piece.polygons.push_back(std::move(projected));
                } else {
                    for (const auto& line : clipped) {
                        std::vector<LngLat> l;
                        for (const auto& p : line) l.push_back(tileLngLat(sub, p[0], p[1]));
                        piece.lines.push_back(std::move(l));
                    }
                }
            }
            if (!piece.lines.empty() || !piece.polygons.empty()) out.push_back(std::move(piece));
        }
    }
    return out;
}

} // namespace

const std::vector<SourceFeature::Piece>& SourceFeature::pieces() const {
    if (!piecesRead) piecesRead = std::make_shared<const std::vector<Piece>>(slice(*this));
    return *piecesRead;
}

const std::vector<SourceFeature>& Gather::features(ObjectSource source, const std::string& sourceLayer) const {
    if (!cache && !read) read = std::make_shared<FeatureCache>();
    auto& layers = (cache ? cache : read)->layers;
    const auto [found, added] = layers.try_emplace({source, sourceLayer});
    auto& out = found->second;
    if (!added) return out;
    const auto it = tiles.find(source);
    if (it == tiles.end()) return out;
    // A tile drawn before, from the same data at the same zoom, hands over its features and what they have read
    std::vector<SourceFeature>* before = nullptr;
    std::map<std::tuple<const GeometryTileData*, CanonicalTileID, uint8_t>, std::pair<std::size_t, std::size_t>> runs;
    if (cache && cache->previous) {
        if (const auto kept = cache->previous->layers.find({source, sourceLayer}); kept != cache->previous->layers.end()) {
            before = &kept->second;
            for (std::size_t k = 0; k < before->size();) {
                const auto& f = (*before)[k];
                std::size_t end = k + 1;
                while (end < before->size() && (*before)[end].data == f.data && (*before)[end].tile == f.tile &&
                       (*before)[end].zoom == f.zoom) {
                    end++;
                }
                runs.try_emplace({f.data.get(), f.tile, f.zoom}, k, end);
                k = end;
            }
        }
    }
    for (const auto& tile : it->second) {
        if (!tile.data) continue;
        if (const auto run = runs.find({tile.data.get(), tile.id, tile.zoom}); run != runs.end()) {
            for (auto k = run->second.first; k < run->second.second; k++) out.push_back(std::move((*before)[k]));
            runs.erase(run);
            continue;
        }
        std::shared_ptr<const GeometryTileLayer> layer = tile.data->getLayer(sourceLayer);
        if (!layer) continue;
        for (std::size_t i = 0; i < layer->featureCount(); i++) {
            out.push_back({layer, layer->getFeature(i), tile.id, tile.zoom, tile.data, nullptr, nullptr, nullptr});
        }
    }
    return out;
}

} // namespace objects
} // namespace mln
