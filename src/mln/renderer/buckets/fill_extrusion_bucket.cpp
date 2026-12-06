#include <mln/renderer/buckets/fill_extrusion_bucket.hpp>

#include <mln/map/transform_state.hpp>
#include <mln/renderer/bucket_parameters.hpp>
#include <mln/renderer/layers/render_fill_extrusion_layer.hpp>
#include <mln/renderer/render_static_data.hpp>
#include <mln/style/layers/fill_extrusion_layer_impl.hpp>
#include <mln/util/constants.hpp>
#include <mln/util/math.hpp>

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4244)
#endif

#include <mapbox/earcut.hpp>

#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <algorithm>
#include <cassert>
#include <cmath>
#include <concepts>
#include <ranges>

namespace mapbox {
namespace util {
template <>
struct nth<0, mln::GeometryCoordinate> {
    static int64_t get(const mln::GeometryCoordinate& t) { return t.x; };
};

template <>
struct nth<1, mln::GeometryCoordinate> {
    static int64_t get(const mln::GeometryCoordinate& t) { return t.y; };
};

} // namespace util
} // namespace mapbox

namespace mln {

using namespace style;

struct GeometryTooLongException : std::exception {};

FillExtrusionBucket::FillExtrusionBucket(
    const FillExtrusionBucket::PossiblyEvaluatedLayoutProperties& layout_,
    const std::map<std::string, Immutable<style::LayerProperties>>& layerPaintProperties,
    const float zoom,
    const uint32_t /* overscaling */)
    : layout(std::move(layout_)) {
    for (const auto& pair : layerPaintProperties) {
        paintPropertyBinders.emplace(
            std::piecewise_construct,
            std::forward_as_tuple(pair.first),
            std::forward_as_tuple(getEvaluated<FillExtrusionLayerProperties>(pair.second), zoom));
    }
}

FillExtrusionBucket::~FillExtrusionBucket() {
    sharedVertices->release();
}

void FillExtrusionBucket::addFeature(const GeometryTileFeature& feature,
                                     const GeometryCollection& geometry,
                                     const ImagePositions& patternPositions,
                                     const PatternLayerMap& patternDependencies,
                                     std::size_t index,
                                     const CanonicalTileID& canonical) {
    const float roundedCornerMeters = layout.get<FillExtrusionRoundedCornerDistance>();
    const double roundedCornerDistance = roundedCornerMeters > 0 ? tileUnitsForMeters(roundedCornerMeters, canonical)
                                                                 : 0;

    const auto vertexOffset = vertices.elements();

    for (auto& rawPolygon : classifyRings(geometry)) {
        // A copy of a polygon that lies wholly in the tile buffer is cut off at the buffer edge, so
        // its centroid, and with it its terrain elevation, differs from the copy in the tile that
        // holds it. Drawn together they step across the roof. Like maplibre-gl-js, draw it only there.
        if (rawPolygon.empty() || isEntirelyOutside(rawPolygon.front())) continue;

        // Optimize polygons with many interior rings for earcut tessellation.
        limitHoles(rawPolygon, 500);

        // Rounded corners differ between tiles where a tile cut the polygon, so rounded walls along the cuts are not
        // drawn.
        const bool rounded = roundedCornerDistance > 0;

        const GeometryCollection polygon = roundPolygonCorners(rawPolygon, roundedCornerDistance);

        std::size_t totalVertices = 0;
        for (const auto& ring : polygon) {
            totalVertices += ring.size();
            if (totalVertices > std::numeric_limits<uint16_t>::max()) throw GeometryTooLongException();
        }

        if (totalVertices == 0) continue;

        // Polygon centroid, so the whole extrusion is raised by a single terrain elevation
        // instead of shearing across a slope (as gl-js does). Every ring takes part, holes included.
        Point<int16_t> centroid{0, 0};
        Point<double> accum{0.0, 0.0};
        std::size_t sampled = 0;
        for (const auto& ring : polygon) {
            for (std::size_t i = 0; i < ring.size(); ++i) {
                // A closed ring repeats its first vertex at the end. Counting it twice pulls the
                // centroid towards wherever the ring happens to start, so leave it out.
                if (i + 1 == ring.size() && ring.size() > 1 && ring.front() == ring.back()) continue;
                accum.x += ring[i].x;
                accum.y += ring[i].y;
                ++sampled;
            }
        }
        if (sampled > 0) {
            centroid.x = static_cast<int16_t>(std::floor(accum.x / static_cast<double>(sampled)));
            centroid.y = static_cast<int16_t>(std::floor(accum.y / static_cast<double>(sampled)));
        }

        std::vector<uint32_t> flatIndices;
        flatIndices.reserve(totalVertices);

        std::size_t startVertices = vertices.elements();

        if (triangleSegments.empty() || triangleSegments.back().vertexLength + (5 * (totalVertices - 1) + 1) >
                                            std::numeric_limits<uint16_t>::max()) {
            triangleSegments.emplace_back(startVertices, triangles.elements());
        }

        auto& triangleSegment = triangleSegments.back();
        assert(triangleSegment.vertexLength <= std::numeric_limits<uint16_t>::max());
        auto triangleIndex = static_cast<uint16_t>(triangleSegment.vertexLength);

        assert(triangleIndex + (5 * (totalVertices - 1) + 1) <= std::numeric_limits<uint16_t>::max());

        // p2 is unset for the last vertex of a ring, and for a wall that is not drawn.
        const auto processRingPoints = [&](const Point<double>& p1,
                                           const std::optional<Point<double>>& p2,
                                           const std::optional<WallNormals>& normals,
                                           std::size_t& edgeDistance) {
#if MLN_USE_FILL_EXTRUSION_INSTANCING
            vertices.emplace_back(layoutVertex(p1, edgeDistance, !p2, centroid, normals));
            flatIndices.emplace_back(triangleIndex);
            triangleIndex++;

            if (p2) {
                const size_t dist = util::dist<uint16_t>(p1, *p2);
                if (edgeDistance + dist > static_cast<size_t>(std::numeric_limits<uint16_t>::max())) {
                    edgeDistance = 0;
                }

                edgeDistance += dist;
            }
#else
            vertices.emplace_back(FillExtrusionBucket::layoutVertex(p1, 0, 0, 1, edgeDistance, centroid));
            flatIndices.emplace_back(triangleIndex);
            triangleIndex++;

            if (p2) {
                const Point<double> perp = util::unit(util::perp(*p2 - p1));
                const Point<double> start = normals ? normals->start : perp;
                const Point<double> end = normals ? normals->end : perp;

                const size_t dist = util::dist<uint16_t>(p1, *p2);
                if (edgeDistance + dist > static_cast<size_t>(std::numeric_limits<uint16_t>::max())) {
                    edgeDistance = 0;
                }

                vertices.emplace_back(FillExtrusionBucket::layoutVertex(*p2, end.x, end.y, 0, edgeDistance, centroid));
                vertices.emplace_back(FillExtrusionBucket::layoutVertex(*p2, end.x, end.y, 1, edgeDistance, centroid));

                edgeDistance += dist;

                vertices.emplace_back(
                    FillExtrusionBucket::layoutVertex(p1, start.x, start.y, 0, edgeDistance, centroid));
                vertices.emplace_back(
                    FillExtrusionBucket::layoutVertex(p1, start.x, start.y, 1, edgeDistance, centroid));

                // ┌──────┐
                // │ 0  1 │ Counter-Clockwise winding order.
                // │      │ Triangle 1: 0 => 2 => 1
                // │ 2  3 │ Triangle 2: 1 => 2 => 3
                // └──────┘
                triangles.emplace_back(triangleIndex, triangleIndex + 2, triangleIndex + 1);
                triangles.emplace_back(triangleIndex + 1, triangleIndex + 2, triangleIndex + 3);
                triangleIndex += 4;
                triangleSegment.vertexLength += 4;
                triangleSegment.indexLength += 6;
            }
#endif
        };

        for (const auto& ring : polygon) {
            const std::size_t nVertices = ring.size();
            if (nVertices == 0) continue;

            // No wall on a ring that lies wholly outside the tile.
            const bool hasWalls = !isEntirelyOutside(ring);
            const auto wallNormals = rounded && hasWalls ? roundedWallNormals(ring)
                                                         : std::vector<std::optional<WallNormals>>();
            std::size_t edgeDistance = 0;
            for (std::size_t i = 0; i < nVertices; i++) {
                const auto p1 = convertPoint<double>(ring[i]);
                std::optional<Point<double>> p2;
                std::optional<WallNormals> normals;
                if (i < nVertices - 1 && hasWalls && (!rounded || wallNormals[i + 1])) {
                    p2 = convertPoint<double>(ring[i + 1]);
                    if (rounded) {
                        normals = wallNormals[i + 1];
                    }
                }
                processRingPoints(p1, p2, normals, edgeDistance);
            }
        }

        const std::vector<uint32_t> indices = mapbox::earcut(polygon);

        std::size_t nIndices = indices.size();
        assert(nIndices % 3 == 0);

        for (std::size_t i = 0; i < nIndices; i += 3) {
            // Counter-Clockwise winding order.
            triangles.emplace_back(static_cast<uint16_t>(flatIndices[indices[i]]),
                                   static_cast<uint16_t>(flatIndices[indices[i + 2]]),
                                   static_cast<uint16_t>(flatIndices[indices[i + 1]]));
        }

        triangleSegment.vertexLength += totalVertices;
        triangleSegment.indexLength += nIndices;

        if (instanceSegments.empty()) {
            instanceSegments.emplace_back(RenderStaticData::fillExtrusionSegment());
        }
        instanceSegments.back().instanceCount += totalVertices;
    }

    for (auto& pair : paintPropertyBinders) {
        const auto it = patternDependencies.find(pair.first);
        if (it != patternDependencies.end()) {
            pair.second.populateVertexVectors(
                feature, vertices.elements(), index, patternPositions, it->second, canonical);
        } else {
            pair.second.populateVertexVectors(feature, vertices.elements(), index, patternPositions, {}, canonical);
        }
    }

    if (retainFeaturesById) {
        const auto vertexCount = vertices.elements() - vertexOffset;
        if (vertexCount > 0) {
            retainFeature(feature, vertexOffset, vertexCount);
        }
    }
}

void FillExtrusionBucket::upload([[maybe_unused]] gfx::UploadPass& uploadPass) {
    uploaded = true;
    // Layout is final: once these are in GPU buffers the CPU copies are dropped, unless the map
    // reads them back to report rendered features.
    if (retainFeaturesById) {
        return;
    }
    sharedVertices->release();
    sharedTriangles->release();
    for (auto& pair : paintPropertyBinders) {
        pair.second.release();
    }
}

bool FillExtrusionBucket::hasData() const {
    return !triangleSegments.empty();
}

float FillExtrusionBucket::getQueryRadius(const RenderLayer& layer) const {
    const auto& evaluated = getEvaluated<FillExtrusionLayerProperties>(layer.evaluatedProperties);
    const std::array<float, 2>& translate = evaluated.get<FillExtrusionTranslate>();
    return util::length(translate[0], translate[1]);
}

void FillExtrusionBucket::update(const FeatureStates& states,
                                 const GeometryTileLayer& layer,
                                 const std::string& layerID,
                                 const ImagePositions& imagePositions) {
    auto it = paintPropertyBinders.find(layerID);
    if (it != paintPropertyBinders.end()) {
        it->second.updateVertexVectors(states, layer, imagePositions);
        uploaded = false;
        paintRevision++;

        sharedVertices->updateModified();
    }
}

std::array<float, 3> FillExtrusionBucket::lightColor(const EvaluatedLight& light) {
    const auto color = light.get<LightColor>();
    return {{color.r, color.g, color.b}};
}

std::array<float, 3> FillExtrusionBucket::lightPosition(const EvaluatedLight& light, const TransformState& state) {
    auto lightPos = light.get<LightPosition>().getCartesian();
    mat3 lightMat;
    matrix::identity(lightMat);
    if (light.get<LightAnchor>() == LightAnchorType::Viewport) {
        matrix::rotate(lightMat, lightMat, -state.getBearing());
    }
    matrix::transformMat3f(lightPos, lightPos, lightMat);
    return lightPos;
}

float FillExtrusionBucket::lightIntensity(const EvaluatedLight& light) {
    return light.get<LightIntensity>();
}

} // namespace mln
