#pragma once

#include <mln/gfx/index_buffer.hpp>
#include <mln/gfx/vertex_buffer.hpp>
#include <mln/renderer/bucket.hpp>
#include <mln/renderer/paint_property_binder.hpp>
#include <mln/renderer/render_light.hpp>
#include <mln/shaders/segment.hpp>
#include <mln/style/layers/fill_extrusion_layer_properties.hpp>
#include <mln/tile/geometry_tile_data.hpp>
#include <mln/util/subdivision_granularity.hpp>

#include <functional>

namespace mln {

class BucketParameters;
class RenderFillExtrusionLayer;

using FillExtrusionBinders = PaintPropertyBinders<style::FillExtrusionPaintProperties::DataDrivenProperties>;
using FillExtrusionStaticVertex = gfx::Vertex<TypeList<attributes::pos>>;
using FillExtrusionGroundVertex = gfx::Vertex<TypeList<attributes::anchor_elevation>>;

#if MLN_USE_FILL_EXTRUSION_INSTANCING
// NOTE: this struct is aliased directly as the OutlineInstance SSBO on
// Metal/Vulkan (the shared vertex buffer IS the instance buffer, see
// vulkan::Drawable::setSharedBuffers), so its byte layout must match the
// shader-side OutlineInstance struct exactly: pos and centroid each pack two
// int16 into one 32-bit word, and wall_normals four int8 (std430 stride 16). Do not add members with
// wider alignment (e.g. a GLSL ivec2 aligns to 8 and desyncs the stride).
// wall_normals holds the normals at the start and end of the wall to the next vertex, or zeros for its own normal.
using FillExtrusionLayoutVertex =
    gfx::Vertex<TypeList<attributes::pos, attributes::decimals_ed, attributes::centroid, attributes::wall_normals>>;
#else
using FillExtrusionLayoutVertex =
    gfx::Vertex<TypeList<attributes::pos, attributes::decimals_ed, attributes::normal2d, attributes::centroid>>;
#endif

class FillExtrusionBucket final : public Bucket {
public:
    void setSubdivisionGranularity(const SubdivisionGranularitySetting& value) { subdivisionGranularity = value; }

    ~FillExtrusionBucket() override;
    using PossiblyEvaluatedPaintProperties = style::FillExtrusionPaintProperties::PossiblyEvaluated;
    using PossiblyEvaluatedLayoutProperties = style::FillExtrusionLayoutProperties::PossiblyEvaluated;

    FillExtrusionBucket(const PossiblyEvaluatedLayoutProperties& layout,
                        const std::map<std::string, Immutable<style::LayerProperties>>&,
                        float zoom,
                        uint32_t overscaling);

    void addFeature(const GeometryTileFeature&,
                    const GeometryCollection&,
                    const mln::ImagePositions&,
                    const PatternLayerMap&,
                    std::size_t featureIndex,
                    const CanonicalTileID&) override;

    bool hasData() const override;

    void upload(gfx::UploadPass&) override;

    float getQueryRadius(const RenderLayer&) const override;

    void update(const FeatureStates&, const GeometryTileLayer&, const std::string&, const ImagePositions&) override;

#if MLN_USE_FILL_EXTRUSION_INSTANCING
    static FillExtrusionLayoutVertex layoutVertex(const Point<double>& p,
                                                  uint16_t edgeDistance,
                                                  bool isDiscarded,
                                                  Point<int16_t> centroid,
                                                  const std::optional<WallNormals>& normals = std::nullopt) {
        auto intPart = Point<double>(std::floor(p.x), std::floor(p.y));
        // Multiply factional part by 2^7 to pack them into integers [0..127]
        auto fracPart = convertPoint<uint8_t>((p - intPart) * 128.0);
        const auto pack = [](double n) {
            return static_cast<int8_t>(::round(n * 127.0));
        };

        return FillExtrusionLayoutVertex{
            .a1 = {static_cast<int16_t>(intPart.x), static_cast<int16_t>(intPart.y)},
            .a2 =
                {// We pack a bool (`isDiscarded`) indicating whether this instance is discarded
                 static_cast<uint16_t>((fracPart.x * 256 + fracPart.y) * 2 + (isDiscarded ? 1 : 0)),
                 // The edgeDistance attribute is used for wrapping fill_extrusion patterns
                 edgeDistance},
            .a3 = {centroid.x, centroid.y},
            .a4 = normals ? std::array<int8_t, 4>{pack(normals->start.x),
                                                  pack(normals->start.y),
                                                  pack(normals->end.x),
                                                  pack(normals->end.y)}
                          : std::array<int8_t, 4>{0, 0, 0, 0}};
    }
#else
    static FillExtrusionLayoutVertex layoutVertex(const Point<double>& p,
                                                  double nx,
                                                  double ny,
                                                  unsigned short t,
                                                  uint16_t edgeDistance,
                                                  Point<int16_t> centroid) {
        const auto factor = pow(2, 14);
        auto intPart = Point<double>(std::floor(p.x), std::floor(p.y));
        // Multiply factional part by 2^7 to pack them into integers [0..127]
        auto fracPart = convertPoint<uint8_t>((p - intPart) * 128.0);

        return FillExtrusionLayoutVertex{
            .a1 = {static_cast<int16_t>(intPart.x), static_cast<int16_t>(intPart.y)},
            .a2 =
                {// We pack a bool (`t`) indicating whether it is an upper or lower vertex
                 static_cast<uint16_t>((fracPart.x * 256 + fracPart.y) * 2 + t),
                 // The edgedistance attribute is used for wrapping fill_extrusion patterns
                 edgeDistance},
            // Multiply normal vector components in the 2D plane by 2^14 to pack them into integers
            .a3 = {static_cast<int16_t>(nx * factor), static_cast<int16_t>(ny * factor)},
            .a4 = {centroid.x, centroid.y}};
    }
#endif

    PossiblyEvaluatedLayoutProperties layout;

    static std::array<float, 3> lightColor(const EvaluatedLight&);
    static std::array<float, 3> lightPosition(const EvaluatedLight&, const TransformState&);
    static float lightIntensity(const EvaluatedLight&);

    using VertexVector = gfx::VertexVector<FillExtrusionLayoutVertex>;
    const std::shared_ptr<VertexVector> sharedVertices = std::make_shared<VertexVector>();
    VertexVector& vertices = *sharedVertices;

    using TriangleIndexVector = gfx::IndexVector<gfx::Triangles>;
    const std::shared_ptr<TriangleIndexVector> sharedTriangles = std::make_shared<TriangleIndexVector>();
    TriangleIndexVector& triangles = *sharedTriangles;

    SegmentVector triangleSegments;
    SubdivisionGranularitySetting subdivisionGranularity;
    SegmentVector instanceSegments;

    std::unordered_map<std::string, FillExtrusionBinders> paintPropertyBinders;

    /// Counts the feature-state repaints, which the shading's maps must be drawn again for
    uint64_t paintRevision = 0;

    /// Each vertex's lowest and highest ground under 3D terrain, created by `ensureGround`
    using GroundVector = gfx::VertexVector<FillExtrusionGroundVertex>;
    std::shared_ptr<GroundVector> sharedGround;
    /// Bumped whenever a polygon's ground moves: what the shading drew of the bucket is then stale
    uint64_t groundRevision = 0;
    /// What the ground was last read from: the terrain's height index, and a signature of its tiles around this one
    const void* groundIndex = nullptr;
    std::size_t groundSignature = 0;

    const std::shared_ptr<GroundVector>& ensureGround();
    /// Reads each polygon's ground again with `elevationAt` (tile units to exaggerated metres), rewriting only those
    /// that moved by `fill_extrusion::anchorTolerance` or more. Returns whether any did.
    bool updateGround(const std::function<float(double, double)>& elevationAt);

private:
    /// A polygon's vertices from `start` on, the anchor they share, and the ground last read for it
    struct GroundRun {
        uint32_t start;
        Point<int16_t> anchor;
        float lowest = 0;
        float highest = 0;
    };
    std::vector<GroundRun> groundRuns;
    bool groundRead = false;
    uint32_t overscaling = 1;
};

} // namespace mln
