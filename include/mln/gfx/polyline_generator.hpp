#pragma once

#include <mln/util/geometry.hpp>
#include <mln/tile/geometry_tile_data.hpp>
#include <mln/style/types.hpp>
#include <mln/gfx/vertex_vector.hpp>
#include <mln/gfx/index_vector.hpp>
#include <mln/shaders/segment.hpp>
#include <mln/util/math.hpp>

#include <cstdint>
#include <cstddef>
#include <vector>
#include <functional>
#include <optional>

namespace mln {
namespace gfx {

class PolylineGeneratorDistances {
public:
    PolylineGeneratorDistances(double clipStart_, double clipEnd_, double total_)
        : clipStart(clipStart_),
          clipEnd(clipEnd_),
          total(total_) {}

    // Scale line distance from tile units to [0, 2^15).
    double scaleToMaxLineDistance(double tileDistance) const;

    // Progress along the whole original line, 0 to 1, at a distance into the part the tile holds.
    double progress(double tileDistance) const;

private:
    double clipStart;
    double clipEnd;
    double total;
};

/// Where a generated vertex comes from, reported once per vertex in order.
struct PolylineVertexSource {
    /// Progress along the whole line when `clipDistances` is set, or 0.
    double progress;
    /// Index into the coordinates of the line vertex it belongs to.
    std::size_t index;
    /// The normal the line is extruded along there, from which its direction follows.
    Point<double> normal;
};

struct PolylineGeneratorOptions {
    FeatureType type{FeatureType::LineString};
    style::LineJoinType joinType{style::LineJoinType::Miter};
    float miterLimit{2.f};
    style::LineCapType beginCap{style::LineCapType::Butt};
    style::LineCapType endCap{style::LineCapType::Butt};
    float roundLimit{1.f};
    uint32_t overscaling{1};
    std::optional<PolylineGeneratorDistances> clipDistances;
    std::function<void(const PolylineVertexSource&)> vertexSource;
};

template <class PolylineLayoutVertex, class PolylineSegment>
class PolylineGenerator {
public:
    using Vertices = gfx::VertexVector<PolylineLayoutVertex>;
    using Segments = std::vector<PolylineSegment>;
    // `o` is the vector `line-offset` moves the vertex along.
    using LayoutVertexFunc = std::function<PolylineLayoutVertex(
        Point<int16_t> p, Point<double> e, Point<double> o, bool round, bool up, int8_t dir, int32_t linesofar)>;
    using CreateSegmentFunc = std::function<PolylineSegment(std::size_t vertexOffset, std::size_t indexOffset)>;
    using GetSegmentFunc = std::function<mln::SegmentBase&(PolylineSegment& segment)>;
    using Indexes = gfx::IndexVector<gfx::Triangles>;

public:
    PolylineGenerator(Vertices& polylineVertices,
                      LayoutVertexFunc layoutVertexFunc,
                      Segments& polylineSegments,
                      CreateSegmentFunc createSegmentFunc,
                      GetSegmentFunc getSegmentFunc,
                      Indexes& polylineIndexes);
    ~PolylineGenerator() = default;

    void generate(const GeometryCoordinates& coordinates, const PolylineGeneratorOptions& options);

private:
    struct TriangleElement;

    void addCurrentVertex(const GeometryCoordinate& currentCoordinate,
                          double& distance,
                          const Point<double>& normal,
                          double endLeft,
                          double endRight,
                          bool round,
                          std::size_t startVertex,
                          std::vector<TriangleElement>& triangleStore,
                          const PolylineGeneratorOptions& options,
                          const Point<double>& offsetNormal,
                          double offsetFallback = 0);
    void addPieSliceVertex(const GeometryCoordinate& currentVertex,
                           double distance,
                           const Point<double>& extrude,
                           const Point<double>& offsetNormal,
                           bool lineTurnsLeft,
                           std::size_t startVertex,
                           std::vector<TriangleElement>& triangleStore,
                           const PolylineGeneratorOptions& options);
    void reportVertex(double distance, const PolylineGeneratorOptions& options) const;

private:
    Vertices& vertices;
    LayoutVertexFunc layoutVertex;
    Segments& segments;
    CreateSegmentFunc createSegment;
    GetSegmentFunc getSegment;
    Indexes& indexes;

    std::ptrdiff_t e1;
    std::ptrdiff_t e2;
    std::ptrdiff_t e3;

    std::size_t sourceIndex = 0;
    Point<double> sourceNormal;
};

} // namespace gfx
} // namespace mln
