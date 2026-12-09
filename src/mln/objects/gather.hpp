#pragma once

#include <mln/tile/geometry_tile_data.hpp>
#include <mln/tile/tile_id.hpp>

#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

namespace mln {
namespace objects {

/// The source an object spec reads: Barrelman's detail bundle, its street furniture, or the basemap.
enum class ObjectSource : uint8_t {
    Detail,
    Furniture,
    Basemap,
};

using LngLat = std::array<double, 2>;
using Point = std::array<double, 2>;
using Ring = std::vector<Point>;

struct Bounds {
    double minX, minY, maxX, maxY;
};

inline double mercX(double lng) {
    return (lng + 180) / 360;
}
inline double mercY(double lat) {
    const double s = std::sin(lat * std::numbers::pi / 180);
    return 0.5 - std::log((1 + s) / (1 - s)) / (4 * std::numbers::pi);
}
inline double lngOf(double x) {
    return x * 360 - 180;
}
inline double latOf(double y) {
    return (360 / std::numbers::pi) * std::atan(std::exp((1 - 2 * y) * std::numbers::pi)) - 90;
}

/// JavaScript's `Math.round`.
inline double jsRound(double x) {
    return std::floor(x + 0.5);
}

/// One feature as the web's `querySourceFeatures` hands it over: its tile, properties and lng/lat geometry.
struct SourceFeature {
    /// Held for the feature, which reads its layer's tables.
    std::shared_ptr<const GeometryTileLayer> layer;
    std::unique_ptr<const GeometryTileFeature> feature;
    CanonicalTileID tile;
    /// The zoom the tile is drawn at; above the tile's own the web reads it cut into that zoom's tiles.
    uint8_t zoom = 0;
    /// The tile data read, held so a later gather can tell the same tile from a new one at its address
    std::shared_ptr<const GeometryTileData> data;

    FeatureType type() const { return feature->getType(); }
    std::optional<Value> value(const std::string& key) const { return feature->getValue(key); }
    std::optional<std::string> string(const std::string& key) const;
    /// `feature.id`, as JavaScript prints it.
    std::optional<std::string> id() const;
    /// Its lines, or a polygon's rings, in lng/lat (the web's `linesOf`), read once.
    const std::vector<std::vector<LngLat>>& lines() const;
    /// Its lines projected directly to Mercator [0, 1] without trig round-trips.
    std::vector<Ring> mercatorLines() const;
    /// Its polygons as mercator rings (the web's `polygonsOf`), read once.
    const std::vector<std::vector<Ring>>& polygons() const;
    /// Tight Mercator bounding box of its raw tile geometry, without ring classification or trig.
    std::optional<Bounds> featureBounds() const;
    /// Its polygons as lng/lat rings.
    std::vector<std::vector<std::vector<LngLat>>> lngLatPolygons() const;
    /// A point feature's lng/lat.
    std::optional<LngLat> point() const;
    /// The tile it came from, in mercator units and in degrees (west, south, east, north).
    Bounds tileBounds() const;
    std::array<double, 4> tileDegrees() const;

    /// The feature as GL JS hands it over from each overzoomed tile it reaches (`sliceVectorTileLayer`): cut to the
    /// tile and a buffer of 128 of its 4096 units, one piece per tile; the whole feature when the tile is not
    /// overzoomed.
    struct Piece {
        CanonicalTileID tile;
        std::vector<std::vector<LngLat>> lines;
        std::vector<std::vector<Ring>> polygons;
        Bounds bounds;
        std::array<double, 4> degrees;
    };
    /// Read once: a gather over the same tiles plants the same features again.
    const std::vector<Piece>& pieces() const;

    /// What `lines` and `pieces` read
    mutable std::shared_ptr<const std::vector<std::vector<LngLat>>> linesRead;
    mutable std::shared_ptr<const std::vector<Piece>> piecesRead;
    mutable std::shared_ptr<const std::vector<std::vector<Ring>>> polygonsRead;
};

/// The camera over the ground in mercator units, its focal length and the target spacing in CSS pixels.
struct PlantingCamera {
    double x = 0, y = 0, altitude = 1, focal = 1, spacing = 5;
};

/// What a gather knows of the view (the web's `map.getZoom`, `getCenter`, `getBounds`).
struct View {
    double zoom = 0;
    LngLat center{0, 0};
    /// West, south, east, north; unset where the view cannot be bounded.
    std::optional<std::array<double, 4>> bounds;
    PlantingCamera camera;
};

/// One drawn tile of a source.
struct GatherTile {
    CanonicalTileID id;
    uint8_t zoom = 0;
    std::shared_ptr<const GeometryTileData> data;
};

/// The features read from a set of drawn tiles, kept for the gathers over the same tiles.
struct FeatureCache {
    /// Names the drawn tiles the features were read from.
    std::string tiles;
    std::map<std::pair<ObjectSource, std::string>, std::vector<SourceFeature>> layers;
    /// The cache of the tiles drawn before: a tile still drawn takes its features from it, with what they read
    std::shared_ptr<FeatureCache> previous;
};

/// Everything one gather reads: each source's drawn tiles in the web's tile order, and the view.
struct Gather {
    std::map<ObjectSource, std::vector<GatherTile>> tiles;
    View view;
    /// Where the features read are kept, its `tiles` naming these tiles; null to read them for this gather only.
    std::shared_ptr<FeatureCache> cache;

    /// Every feature of a source-layer over the drawn tiles (the web's `sourceFeatures`), read once per cache.
    const std::vector<SourceFeature>& features(ObjectSource, const std::string& sourceLayer) const;

    /// The features read without a cache, for this gather only
    mutable std::shared_ptr<FeatureCache> read;
};

} // namespace objects
} // namespace mln
