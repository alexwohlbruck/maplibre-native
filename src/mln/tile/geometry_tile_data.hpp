#pragma once

#include <mln/util/geometry.hpp>
#include <mln/util/feature.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace mlt {
class MapLibreTile;
}
namespace mln {

class CanonicalTileID;

// Normalized vector tile coordinates.
// Each geometry coordinate represents a point in a bidimensional space,
// varying from -V...0...+V, where V is the maximum extent applicable.
using GeometryCoordinate = Point<int16_t>;

class GeometryCoordinates : public std::vector<GeometryCoordinate> {
public:
    using coordinate_type = int16_t;

    template <class... Args>
    GeometryCoordinates(Args&&... args)
        : std::vector<GeometryCoordinate>(std::forward<Args>(args)...) {}
    GeometryCoordinates(std::initializer_list<GeometryCoordinate> args)
        : std::vector<GeometryCoordinate>(args) {}
    GeometryCoordinates() = default;
};

class GeometryCollection : public std::vector<GeometryCoordinates> {
public:
    using coordinate_type = int16_t;
    template <class... Args>
    GeometryCollection(Args&&... args)
        : std::vector<GeometryCoordinates>(std::forward<Args>(args)...) {}
    GeometryCollection(std::initializer_list<GeometryCoordinates> args)
        : std::vector<GeometryCoordinates>(args) {}
    GeometryCollection(GeometryCollection&&) = default;
    GeometryCollection& operator=(GeometryCollection&&) = default;
    GeometryCollection() = default;

    GeometryCollection clone() const { return GeometryCollection(*this); }

    const auto& getTriangles() const { return triangles; }
    void setTriangles(std::shared_ptr<const mlt::MapLibreTile> owner, std::span<const std::uint32_t> triangles_) {
        triangleOwner = std::move(owner);
        triangles = triangles_;
    }

private:
    GeometryCollection(const GeometryCollection&) = default;

    std::shared_ptr<const mlt::MapLibreTile> triangleOwner;
    std::span<const std::uint32_t> triangles = {};
};

class GeometryTileFeature {
public:
    virtual ~GeometryTileFeature() = default;
    virtual FeatureType getType() const = 0;
    virtual std::optional<Value> getValue(const std::string& key) const = 0;
    virtual const PropertyMap& getProperties() const;
    virtual FeatureIdentifier getID() const { return NullValue{}; }
    virtual const GeometryCollection& getGeometries() const;
};

class GeometryTileLayer {
public:
    virtual ~GeometryTileLayer() = default;
    virtual std::size_t featureCount() const = 0;

    // Returns the feature object at the given position within the layer. The
    // returned feature object may *not* outlive the layer object.
    virtual std::unique_ptr<GeometryTileFeature> getFeature(std::size_t) const = 0;

    virtual std::string getName() const = 0;
};

class GeometryTileData {
public:
    virtual ~GeometryTileData() = default;
    virtual std::unique_ptr<GeometryTileData> clone() const = 0;

    // Returns the layer with the given name. The returned layer object *may*
    // outlive the data object.
    virtual std::unique_ptr<GeometryTileLayer> getLayer(const std::string&) const = 0;

    /// The bytes the data was read from, where it keeps them: fields beyond the layers (deck pieces) are read there.
    virtual std::shared_ptr<const std::string> getRawData() const { return nullptr; }
};

// classifies an array of rings into polygons with outer rings and holes
std::vector<GeometryCollection> classifyRings(const GeometryCollection&);

// Truncate polygon to the largest `maxHoles` inner rings by area.
void limitHoles(GeometryCollection&, uint32_t maxHoles);

Feature::geometry_type convertGeometry(const GeometryTileFeature& geometryTileFeature, const CanonicalTileID& tileID);

GeometryCollection convertGeometry(const Feature::geometry_type& geometryTileFeature, const CanonicalTileID& tileID);

// convert from GeometryTileFeature to Feature (eventually we should eliminate GeometryTileFeature)
Feature convertFeature(const GeometryTileFeature&, const CanonicalTileID&);

// Fix up possibly-non-V2-compliant polygon geometry using angus clipper.
// The result is guaranteed to have correctly wound, strictly simple rings.
GeometryCollection fixupPolygons(const GeometryCollection&);

struct ToGeometryCollection {
    GeometryCollection operator()(const mapbox::geometry::empty&) const { return GeometryCollection(); }
    GeometryCollection operator()(const mapbox::geometry::point<int16_t>& geom) const { return {{geom}}; }
    GeometryCollection operator()(const mapbox::geometry::multi_point<int16_t>& geom) const { return {geom}; }
    GeometryCollection operator()(const mapbox::geometry::line_string<int16_t>& geom) const { return {geom}; }
    GeometryCollection operator()(const mapbox::geometry::multi_line_string<int16_t>& geom) const {
        GeometryCollection collection;
        collection.reserve(geom.size());
        for (const auto& ring : geom) {
            collection.emplace_back(ring);
        }
        return collection;
    }
    GeometryCollection operator()(const mapbox::geometry::polygon<int16_t>& geom) const {
        GeometryCollection collection;
        collection.reserve(geom.size());
        for (const auto& ring : geom) {
            collection.emplace_back(ring);
        }
        return collection;
    }
    GeometryCollection operator()(const mapbox::geometry::multi_polygon<int16_t>& geom) const {
        GeometryCollection collection;
        for (const auto& polygon : geom) {
            for (const auto& ring : polygon) {
                collection.emplace_back(ring);
            }
        }
        return collection;
    }
    GeometryCollection operator()(const mapbox::geometry::geometry_collection<int16_t>&) const {
        GeometryCollection collection;
        return collection;
    }
};

/// Geometry decoded past the int16 range tile coordinates are stored in.
class WideGeometryCollection : public std::vector<std::vector<Point<int32_t>>> {
public:
    using coordinate_type = int32_t;
};

/// Brings decoded geometry into the range a bucket can hold. Lines, whose vertices are stored doubled, are cut at the
/// 15-bit range, and split where they leave and come back, so the part inside keeps its direction; polygons and points
/// are clamped to int16, since rings must stay closed.
GeometryCollection fitToCoordinateRange(const WideGeometryCollection&, FeatureType);
GeometryCollection fitToCoordinateRange(GeometryCollection&&, FeatureType);

/// Tile units per metre at the centre of a tile, as GL JS's `getTileUnitsForMeters` converts them.
double tileUnitsForMeters(double meters, const CanonicalTileID&);

/// Returns `tileDistance` when the rounded corner is visible on screen at `overscaling`, or `0` when sub-pixel.
double effectiveRoundedCornerDistance(double tileDistance, uint32_t overscaling);

/// Whether an edge lies on a line the tile was cut along, outside the tile, rather than on the feature.
bool isBoundaryEdge(const GeometryCoordinate&, const GeometryCoordinate&);

/// Whether every point of a ring lies beyond the same edge of the tile.
bool isEntirelyOutside(const GeometryCoordinates& ring);

/// Rounds each corner of each ring by `distance` tile units, on the integer grid; zero or less leaves it as is.
/// Corners next to a tile cut stay sharp so neighbouring tiles agree.
GeometryCollection roundPolygonCorners(const GeometryCollection& polygon, double distance);

struct WallNormals {
    Point<double> start;
    Point<double> end;
};

/// The normals at both ends of each wall of a rounded ring, indexed by the wall's end vertex, blended across
/// shallow turns so a rounded corner is lit as one curve. Boundary and zero-length walls get none.
std::vector<std::optional<WallNormals>> roundedWallNormals(const GeometryCoordinates& ring);

} // namespace mln
