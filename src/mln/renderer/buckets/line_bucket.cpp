#include <mln/renderer/buckets/line_bucket.hpp>
#include <mln/util/subdivision.hpp>
#include <mln/renderer/bucket_parameters.hpp>
#include <mln/style/layers/line_layer_impl.hpp>
#include <mln/util/math.hpp>
#include <mln/util/constants.hpp>
#include <mln/gfx/polyline_generator.hpp>

#include <cassert>
#include <utility>

namespace mln {

using namespace style;

LineBucket::LineBucket(LineBucket::PossiblyEvaluatedLayoutProperties layout_,
                       const std::map<std::string, Immutable<LayerProperties>>& layerPaintProperties,
                       const float zoom_,
                       const uint32_t overscaling_)
    : layout(std::move(layout_)),
      zoom(zoom_),
      overscaling(overscaling_) {
    bool dashesOffsetLine = false;
    for (const auto& pair : layerPaintProperties) {
        paintPropertyBinders.emplace(std::piecewise_construct,
                                     std::forward_as_tuple(pair.first),
                                     std::forward_as_tuple(getEvaluated<LineLayerProperties>(pair.second), zoom));

        occluded |= getEvaluated<LineLayerProperties>(pair.second).get<LineOcclusionOpacity>() > 0;
        const auto& layerImpl = static_cast<const LineLayerProperties&>(*pair.second).layerImpl();
        if (const auto* offset = layerImpl.variableOffset(); offset && !variableOffset) {
            variableOffset = *offset;
        }
        const auto& offset = layerImpl.paint.get<LineOffset>().value;
        dashesOffsetLine |= !layerImpl.paint.get<LineDasharray>().value.isUndefined() && !offset.isUndefined() &&
                            !(offset.isConstant() && offset.asConstant() == 0);
    }

    const auto& profile = layout.get<LineElevationProfile>();
    elevated = !profile.isConstant() || !profile.constantOr(std::string{}).empty();

    if (variableOffset || elevated || occluded) {
        sharedExtVertices = std::make_shared<gfx::VertexVector<LineExtLayoutVertex>>();
    }
    if (dashesOffsetLine) {
        sharedOffsetDistances = std::make_shared<gfx::VertexVector<LineOffsetDistanceVertex>>();
    }
}

LineBucket::~LineBucket() {
    sharedVertices->release();
    if (sharedExtVertices) sharedExtVertices->release();
    if (sharedOffsetDistances) sharedOffsetDistances->release();
}

void LineBucket::addFeature(const GeometryTileFeature& feature,
                            const GeometryCollection& geometryCollection,
                            const ImagePositions& patternPositions,
                            const PatternLayerMap& patternDependencies,
                            std::size_t index,
                            const CanonicalTileID& canonical) {
    const auto vertexOffset = vertices.elements();

    const float roundedCornerMeters = layout.get<LineRoundedCornerDistance>();
    std::optional<GeometryCollection> rounded;
    if (roundedCornerMeters > 0 && feature.getType() == FeatureType::Polygon) {
        if (const double roundedCornerDistance = effectiveRoundedCornerDistance(
                tileUnitsForMeters(roundedCornerMeters, canonical), overscaling);
            roundedCornerDistance > 0) {
            rounded = roundPolygonCorners(geometryCollection, roundedCornerDistance);
        }
    }
    const GeometryCollection& lines = rounded ? *rounded : geometryCollection;

    const auto runs = elevated ? util::parseElevationProfile(
                                     layout.evaluate<LineElevationProfile>(zoom, feature, canonical), canonical)
                               : std::vector<util::ElevationRun>{};
    for (auto& line : lines) {
        addGeometry(line, feature, canonical, runs);
    }

    if (retainFeaturesById) {
        if (const auto vertexCount = vertices.elements() - vertexOffset; vertexCount > 0) {
            retainFeature(feature, vertexOffset, vertexCount);
        }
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
}

namespace {

// Cells per tile side an elevated line, or one whose hidden parts are drawn, is cut at, so that off the draped
// texture it still follows the terrain.
constexpr uint32_t elevatedGranularity = 64;
// How far from its path a vertex takes the height of a run none of whose points the piece holds.
constexpr double elevationReachMeters = 4;

struct ElevatedCoordinates {
    GeometryCoordinates coordinates;
    std::vector<double> heights;
    std::vector<float> ground;
};

ElevatedCoordinates elevate(const GeometryCoordinates& line,
                            const std::vector<util::ElevationRun>& runs,
                            const CanonicalTileID& canonical) {
    std::vector<Point<double>> points;
    points.reserve(line.size());
    for (const auto& p : line) {
        points.emplace_back(p.x, p.y);
    }
    auto elevatedLine = util::elevateLine(util::subdivideLine(points, elevatedGranularity),
                                          runs,
                                          elevationReachMeters * tileUnitsForMeters(1, canonical));
    ElevatedCoordinates out{
        .coordinates = {}, .heights = std::move(elevatedLine.heights), .ground = std::move(elevatedLine.ground)};
    out.coordinates.reserve(elevatedLine.vertices.size());
    for (const auto& p : elevatedLine.vertices) {
        // Truncated, as GL JS packs a vertex (`x << 1`)
        out.coordinates.emplace_back(static_cast<int16_t>(p.x), static_cast<int16_t>(p.y));
    }
    return out;
}

} // namespace

void LineBucket::addGeometry(const GeometryCoordinates& line,
                             const GeometryTileFeature& feature,
                             const CanonicalTileID& canonical,
                             const std::vector<util::ElevationRun>& runs) {
    // Ignore empty coordinates.
    if (line.empty()) {
        return;
    }
    // A line whose hidden parts are drawn is drawn in 3D for them, on the ground: cut as finely, with no runs
    const auto elevatedLine = elevated || occluded ? std::optional<ElevatedCoordinates>(elevate(line, runs, canonical))
                                                   : std::nullopt;
    // An elevated line is already cut finer than the globe asks, with a height per vertex.
    const uint32_t granularity = subdivisionGranularity.line.getGranularityForZoomLevel(canonical.z);
    GeometryCoordinates subdivided;
    if (!elevatedLine && util::GLOBE_ENABLED && granularity >= 2) {
        subdivided = util::subdivideVertexLine(line, granularity);
    }
    const GeometryCoordinates& coordinates = elevatedLine         ? elevatedLine->coordinates
                                             : subdivided.empty() ? line
                                                                  : subdivided;
    if (coordinates.empty()) {
        return;
    }
    gfx::PolylineGenerator<LineLayoutVertex, SegmentBase> generator(
        vertices,
        LineBucket::layoutVertex,
        segments,
        [](std::size_t vertexOffset, std::size_t indexOffset) -> SegmentBase {
            return SegmentBase(vertexOffset, indexOffset);
        },
        [](auto& seg) -> SegmentBase& { return seg; },
        triangles);

    gfx::PolylineGeneratorOptions options;

    options.type = feature.getType();
    const std::size_t len = [&coordinates] {
        std::size_t l = coordinates.size();
        // If the line has duplicate vertices at the end, adjust length to remove them.
        while (l >= 2 && coordinates[l - 1] == coordinates[l - 2]) {
            l--;
        }
        return l;
    }();

    const std::size_t first = [&coordinates, &len] {
        std::size_t i = 0;
        // If the line has duplicate vertices at the start, adjust index to remove them.
        while (i + 1 < len && coordinates[i] == coordinates[i + 1]) {
            i++;
        }
        return i;
    }();

    // Ignore invalid geometry.
    const std::size_t minLen = (options.type == FeatureType::Polygon ? 3 : 2);
    if (len < minLen) {
        // Warn once, but only if the source geometry is invalid, not if de-duplication made it invalid.
        // This happens, e.g., when attempting to use a GeoJSON `MultiPoint`
        // or `MLNPointCollectionFeature` as the source for a line layer.
        // Unfortunately, we cannot show the layer or source name from here.
        if (coordinates.size() < minLen) {
            static bool warned = false; // not thread-safe, there's a small chance of warning more than once
            if (!warned) {
                warned = true;
                Log::Warning(Event::General, "Invalid geometry in line layer");
            }
        }
        return;
    }

    const auto lineLength = [&] {
        double length = 0.0;
        for (std::size_t i = first; i < len - 1; ++i) {
            length += util::dist<double>(coordinates[i], coordinates[i + 1]);
        }
        return length;
    };

    const auto clip_start = feature.getValue("mapbox_clip_start");
    if (clip_start) {
        const auto clip_end = feature.getValue("mapbox_clip_end");
        if (clip_end) {
            const auto startValue = numericValue<double>(*clip_start);
            const auto endValue = numericValue<double>(*clip_end);
            if (startValue && endValue && *startValue < *endValue) {
                options.clipDistances = gfx::PolylineGeneratorDistances{*startValue, *endValue, lineLength()};
            }
        }
    }

    // A line without clip tags eases its offset over the part the tile holds, which is the whole line when the tiler
    // ships it whole into every tile it touches.
    if (variableOffset && !options.clipDistances) {
        options.clipDistances = gfx::PolylineGeneratorDistances{0.0, 1.0, lineLength()};
    }

    if (sharedExtVertices) {
        Point<double> tangent{1, 0};
        options.vertexSource = [&](const gfx::PolylineVertexSource& source) {
            const float offset = variableOffset ? variableOffsetAt(feature, canonical, source.progress) : 0.0f;
            if (const double length = util::mag(source.normal); length > 0) {
                tangent = {source.normal.y / length, -source.normal.x / length};
            }
            const float height = elevatedLine ? static_cast<float>(elevatedLine->heights[source.index]) : 0.0f;
            const float ground = elevatedLine ? elevatedLine->ground[source.index] : 1.0f;
            sharedExtVertices->emplace_back(LineExtLayoutVertex{
                {{offset}}, {{height, ground, static_cast<float>(tangent.x), static_cast<float>(tangent.y)}}});
        };
    }

    options.joinType = layout.evaluate<LineJoin>(zoom, feature, canonical);
    options.miterLimit = options.joinType == LineJoinType::Bevel ? 1.05f : layout.get<LineMiterLimit>();
    options.beginCap = layout.get<LineCap>();
    options.endCap = options.type == FeatureType::Polygon ? LineCapType::Butt : layout.get<LineCap>();
    options.roundLimit = layout.get<LineRoundLimit>();
    options.overscaling = overscaling;

    const std::size_t startVertex = vertices.elements();
    generator.generate(coordinates, options);
    assert(!sharedExtVertices || sharedExtVertices->elements() == vertices.elements());

    if (sharedOffsetDistances) {
        addOffsetDistances(startVertex, options.clipDistances);
    }
}

float LineBucket::variableOffsetAt(const GeometryTileFeature& feature,
                                   const CanonicalTileID& canonical,
                                   double progress) {
    // Both halves of a vertex, and every vertex of a round join, share one progress.
    if (offsetFeature != &feature || offsetProgress != progress) {
        offsetFeature = &feature;
        offsetProgress = progress;
        const float value = variableOffset->evaluate(
            expression::EvaluationContext(zoom, &feature, progress).withCanonicalTileID(&canonical),
            LineOffset::defaultValue());
        offsetValue = std::isnan(value) ? 0.0f : value;
    }
    return offsetValue;
}

void LineBucket::addOffsetDistances(std::size_t startVertex,
                                    const std::optional<gfx::PolylineGeneratorDistances>& clips) {
    // Between two vertices of one segment the offset line is longer than the segment by the offset times how much
    // further its offset vector reaches along the segment. The vertices of a join share a position and add nothing.
    const double linesofarPerDistance = clips ? clips->scaleToMaxLineDistance(1.0) - clips->scaleToMaxLineDistance(0.0)
                                              : 1.0;
    double offsetDistance = 0;
    Point<double> position;
    Point<double> offset;
    for (std::size_t i = startVertex; i < vertices.elements(); ++i) {
        const auto& vertex = vertices.at(i);
        const Point<double> nextPosition(vertex.a1[0] >> 1, vertex.a1[1] >> 1);
        const double side = (vertex.a1[1] & 1) ? -1.0 : 1.0;
        const Point<double> nextOffset = Point<double>(vertex.a3[0], vertex.a3[1]) * (side / extrudeScale);

        const Point<double> delta = nextPosition - position;
        if (i > startVertex && (delta.x != 0 || delta.y != 0)) {
            const Point<double> reach = nextOffset - offset;
            offsetDistance += (reach.x * delta.x + reach.y * delta.y) / util::mag(delta);
        }
        sharedOffsetDistances->emplace_back(
            LineOffsetDistanceVertex{{{static_cast<float>(offsetDistance * linesofarPerDistance)}}});

        position = nextPosition;
        offset = nextOffset;
    }
}

void LineBucket::upload([[maybe_unused]] gfx::UploadPass& uploadPass) {
    uploaded = true;
    // Layout is final: once these are in GPU buffers the CPU copies are dropped, unless the map
    // reads them back to report rendered features.
    if (retainFeaturesById) {
        return;
    }
    sharedVertices->release();
    if (sharedExtVertices) sharedExtVertices->release();
    if (sharedOffsetDistances) sharedOffsetDistances->release();
    sharedTriangles->release();
    for (auto& pair : paintPropertyBinders) {
        pair.second.release();
    }
}

bool LineBucket::hasData() const {
    return !segments.empty();
}

namespace {
template <class Property>
float get(const LinePaintProperties::PossiblyEvaluated& evaluated,
          const std::string& id,
          const std::map<std::string, LineBinders>& paintPropertyBinders) {
    auto it = paintPropertyBinders.find(id);
    if (it == paintPropertyBinders.end() || !it->second.statistics<Property>().max()) {
        return evaluated.get<Property>().constantOr(Property::defaultValue());
    } else {
        return *it->second.statistics<Property>().max();
    }
}
} // namespace

float LineBucket::getQueryRadius(const RenderLayer& layer) const {
    const auto& evaluated = getEvaluated<LineLayerProperties>(layer.evaluatedProperties);
    const std::array<float, 2>& translate = evaluated.get<LineTranslate>();
    float offset = get<LineOffset>(evaluated, layer.getID(), paintPropertyBinders);
    float lineWidth = get<LineWidth>(evaluated, layer.getID(), paintPropertyBinders);
    float gapWidth = get<LineGapWidth>(evaluated, layer.getID(), paintPropertyBinders);
    if (gapWidth) {
        lineWidth = gapWidth + 2 * lineWidth;
    }

    return lineWidth / 2.0f + std::abs(offset) + util::length(translate[0], translate[1]);
}

void LineBucket::update(const FeatureStates& states,
                        const GeometryTileLayer& layer,
                        const std::string& layerID,
                        const ImagePositions& imagePositions) {
    auto it = paintPropertyBinders.find(layerID);
    if (it != paintPropertyBinders.end()) {
        it->second.updateVertexVectors(states, layer, imagePositions);
        uploaded = false;

        sharedVertices->updateModified();
    }
}

} // namespace mln
