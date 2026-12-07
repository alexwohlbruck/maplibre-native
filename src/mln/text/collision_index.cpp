#include <mln/text/collision_index.hpp>
#include <mln/layout/symbol_instance.hpp>
#include <mln/geometry/feature_index.hpp>
#include <mln/math/log2.hpp>
#include <mln/util/constants.hpp>
#include <mln/util/math.hpp>
#include <mln/math/minmax.hpp>
#include <mln/util/intersection_tests.hpp>
#include <mln/layout/symbol_projection.hpp>

#include <mapbox/geometry/envelope.hpp>

#include <mln/renderer/buckets/symbol_bucket.hpp> // For PlacedSymbol: pull out to another location

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace mln {

namespace {
// When a symbol crosses the edge that causes it to be included in
// collision detection, it will cause changes in the symbols around
// it. This constant specifies how many pixels to pad the edge of
// the viewport for collision detection so that the bulk of the changes
// occur offscreen. Making this constant greater increases label
// stability, but it's expensive.
const float viewportPaddingDefault = 100;
// Viewport padding must be much larger for static tiles to avoid clipped labels.
const float viewportPaddingForStaticTiles = 1024;

inline float findViewportPadding(const TransformState& transformState, MapMode mapMode) {
    if (mapMode == MapMode::Tile) return viewportPaddingForStaticTiles;
    return (transformState.getPitch() != 0.0f) ? viewportPaddingDefault * 2 : viewportPaddingDefault;
}

} // namespace

CollisionIndex::CollisionIndex(const TransformState& transformState_, MapMode mapMode)
    : transformState(transformState_),
      viewportPadding(findViewportPadding(transformState_, mapMode)),
      collisionGrid(transformState.getSize().width + 2 * viewportPadding,
                    transformState.getSize().height + 2 * viewportPadding,
                    25),
      ignoredGrid(transformState.getSize().width + 2 * viewportPadding,
                  transformState.getSize().height + 2 * viewportPadding,
                  25),
      screenRightBoundary(transformState.getSize().width + viewportPadding),
      screenBottomBoundary(transformState.getSize().height + viewportPadding),
      gridRightBoundary(transformState.getSize().width + 2 * viewportPadding),
      gridBottomBoundary(transformState.getSize().height + 2 * viewportPadding),
      pitchFactor(
          static_cast<float>(std::cos(transformState.getPitch()) * transformState.getCameraToCenterDistance())) {}

float CollisionIndex::approximateTileDistance(const TileDistance& tileDistance,
                                              const float lastSegmentAngle,
                                              const float pixelsToTileUnits,
                                              const float cameraToAnchorDistance,
                                              const bool pitchWithMap) const {
    // This is a quick and dirty solution for choosing which collision circles to
    // use (since collision circles are laid out in tile units). Ideally, I
    // think we should generate collision circles on the fly in viewport
    // coordinates at the time we do collision detection.

    // incidenceStretch is the ratio of how much y space a label takes up on a
    // tile while drawn perpendicular to the viewport vs
    //  how much space it would take up if it were drawn flat on the tile
    // Using law of sines, camera_to_anchor/sin(ground_angle) =
    // camera_to_center/sin(incidence_angle) Incidence angle 90 -> head on,
    // sin(incidence_angle) = 1, no stretch Incidence angle 1 -> very oblique,
    // sin(incidence_angle) =~ 0, lots of stretch ground_angle = u_pitch + PI/2
    // -> sin(ground_angle) = cos(u_pitch) incidenceStretch = 1 /
    // sin(incidenceAngle)

    const float incidenceStretch = pitchWithMap ? 1 : cameraToAnchorDistance / pitchFactor;
    const float lastSegmentTile = tileDistance.lastSegmentViewportDistance * pixelsToTileUnits;
    return tileDistance.prevTileDistance + lastSegmentTile +
           (incidenceStretch - 1) * lastSegmentTile * std::abs(std::sin(lastSegmentAngle));
}

bool CollisionIndex::isOffscreen(const CollisionBoundaries& boundaries) const {
    return boundaries[2] < viewportPadding || boundaries[0] >= screenRightBoundary || boundaries[3] < viewportPadding ||
           boundaries[1] >= screenBottomBoundary;
}

bool CollisionIndex::isInsideGrid(const CollisionBoundaries& boundaries) const {
    return boundaries[2] >= 0 && boundaries[0] < gridRightBoundary && boundaries[3] >= 0 &&
           boundaries[1] < gridBottomBoundary;
}

CollisionBoundaries CollisionIndex::projectTileBoundaries(const mat4& posMatrix) const {
    Point<float> topLeft = projectPoint(posMatrix, {0, 0});
    Point<float> bottomRight = projectPoint(posMatrix, {util::EXTENT, util::EXTENT});

    return {{topLeft.x, topLeft.y, bottomRight.x, bottomRight.y}};
}

// The tile border checks below are only well defined when the tile boundaries
// are axis-aligned We are relying on it only being used in MapMode::Tile, where
// that is always the case
inline bool CollisionIndex::isInsideTile(const CollisionBoundaries& boundaries,
                                         const CollisionBoundaries& tileBoundaries) const {
    return boundaries[0] >= tileBoundaries[0] && boundaries[1] >= tileBoundaries[1] &&
           boundaries[2] < tileBoundaries[2] && boundaries[3] < tileBoundaries[3];
}

inline bool CollisionIndex::overlapsTile(const CollisionBoundaries& boundaries,
                                         const CollisionBoundaries& tileBoundaries) const {
    return boundaries[0] < tileBoundaries[2] && boundaries[2] > tileBoundaries[0] &&
           boundaries[1] < tileBoundaries[3] && boundaries[3] > tileBoundaries[1];
}

IntersectStatus CollisionIndex::intersectsTileEdges(const CollisionBox& box,
                                                    Point<float> shift,
                                                    const mat4& posMatrix,
                                                    const float textPixelRatio,
                                                    const CollisionBoundaries& tileEdges,
                                                    const SymbolElevationFn* getElevation) const {
    auto boundaries = getProjectedCollisionBoundaries(posMatrix, shift, textPixelRatio, box, getElevation);
    IntersectStatus result;
    const float x1 = boundaries[0];
    const float y1 = boundaries[1];
    const float x2 = boundaries[2];
    const float y2 = boundaries[3];

    const float tileX1 = tileEdges[0];
    const float tileY1 = tileEdges[1];
    const float tileX2 = tileEdges[2];
    const float tileY2 = tileEdges[3];

    // Check left border
    int minSectionLength = static_cast<int>(std::min(tileX1 - x1, x2 - tileX1));
    if (minSectionLength <= 0) { // Check right border
        minSectionLength = static_cast<int>(std::min(tileX2 - x1, x2 - tileX2));
    }
    if (minSectionLength > 0) {
        result.flags |= IntersectStatus::VerticalBorders;
        result.minSectionLength = minSectionLength;
    }
    // Check top border
    minSectionLength = static_cast<int>(std::min(tileY1 - y1, y2 - tileY1));
    if (minSectionLength <= 0) { // Check bottom border
        minSectionLength = static_cast<int>(std::min(tileY2 - y1, y2 - tileY2));
    }
    if (minSectionLength > 0) {
        result.flags |= IntersectStatus::HorizontalBorders;
        result.minSectionLength = std::min(result.minSectionLength, minSectionLength);
    }
    return result;
}

PlacedFeatureResult CollisionIndex::placeFeature(
    const CollisionFeature& feature,
    std::optional<Point<float>> shift,
    Point<float> translation,
    const TileProjector& tileProjector,
    const LabelPlaneProjector& labelPlane,
    const float textPixelRatio,
    const PlacedSymbol& symbol,
    const float scale,
    const float fontSize,
    const bool allowOverlap,
    const bool pitchWithMap,
    const bool rotateWithMap,
    const bool collisionDebug,
    const std::optional<CollisionBoundaries>& avoidEdges,
    const std::optional<std::function<bool(const RefIndexedSubfeature&)>>& collisionGroupPredicate,
    std::vector<ProjectedCollisionBox>& projectedBoxes,
    const SymbolElevationFn* getElevation,
    std::vector<ProjectedCollisionBox>* debugCircles) {
    assert(projectedBoxes.empty());
    if (!feature.alongLine) {
        const CollisionBox& box = feature.boxes.front();
        const auto projectedPoint = projectAndGetPerspectiveRatio(
            tileProjector, box.anchor + translation, getElevation);
        const float tileToViewport = textPixelRatio * projectedPoint.perspectiveRatio;
        CollisionBoundaries collisionBoundaries;
        bool occluded = projectedPoint.occluded;
        // Mercator keeps the box an upright rectangle about its anchor, as the fork's render tests expect.
        if (transformState.isGlobeRendering() && (pitchWithMap || rotateWithMap)) {
            const auto projectedBox = projectCollisionBox(box,
                                                          tileToViewport,
                                                          scale,
                                                          tileProjector,
                                                          pitchWithMap,
                                                          rotateWithMap,
                                                          projectedPoint,
                                                          shift,
                                                          translation);
            collisionBoundaries = projectedBox.boundaries;
            occluded = pitchWithMap ? projectedBox.allPointsOccluded : projectedPoint.occluded;
        } else {
            collisionBoundaries = getProjectedCollisionBoundaries(
                projectedPoint, shift.value_or(Point<float>{}), textPixelRatio, box);
        }
        projectedBoxes.emplace_back(
            collisionBoundaries[0], collisionBoundaries[1], collisionBoundaries[2], collisionBoundaries[3]);
        if (occluded || projectedPoint.perspectiveRatio < perspectiveRatioCutoff ||
            (avoidEdges && !isInsideTile(collisionBoundaries, *avoidEdges)) || !isInsideGrid(collisionBoundaries) ||
            (!allowOverlap && collisionGrid.hitTest(projectedBoxes.back().box(), collisionGroupPredicate))) {
            return {.placed = false, .offscreen = false, .occluded = occluded};
        }

        return {.placed = true, .offscreen = isOffscreen(collisionBoundaries), .occluded = false};
    } else {
        return placeLineFeature(feature,
                                translation,
                                tileProjector,
                                labelPlane,
                                textPixelRatio,
                                symbol,
                                scale,
                                fontSize,
                                allowOverlap,
                                pitchWithMap,
                                collisionDebug,
                                avoidEdges,
                                collisionGroupPredicate,
                                projectedBoxes,
                                getElevation,
                                debugCircles);
    }
}

namespace {

std::vector<std::vector<Point<float>>> clipPath(
    const std::vector<Point<float>>& line, float x1, float y1, float x2, float y2) {
    std::vector<std::vector<Point<float>>> clipped;
    const auto rounded = [](float x, float y) {
        return Point<float>(std::round(x), std::round(y));
    };
    const auto lerpX = [&](Point<float> a, Point<float> b, float x) {
        return rounded(x, a.y + (b.y - a.y) * ((x - a.x) / (b.x - a.x)));
    };
    const auto lerpY = [&](Point<float> a, Point<float> b, float y) {
        return rounded(a.x + (b.x - a.x) * ((y - a.y) / (b.y - a.y)), y);
    };
    for (std::size_t i = 0; i + 1 < line.size(); i++) {
        Point<float> p0 = line[i];
        Point<float> p1 = line[i + 1];
        if (p0.x < x1 && p1.x < x1) continue;
        if (p0.x < x1)
            p0 = lerpX(p0, p1, x1);
        else if (p1.x < x1)
            p1 = lerpX(p0, p1, x1);
        if (p0.y < y1 && p1.y < y1) continue;
        if (p0.y < y1)
            p0 = lerpY(p0, p1, y1);
        else if (p1.y < y1)
            p1 = lerpY(p0, p1, y1);
        if (p0.x >= x2 && p1.x >= x2) continue;
        if (p0.x >= x2)
            p0 = lerpX(p0, p1, x2);
        else if (p1.x >= x2)
            p1 = lerpX(p0, p1, x2);
        if (p0.y >= y2 && p1.y >= y2) continue;
        if (p0.y >= y2)
            p0 = lerpY(p0, p1, y2);
        else if (p1.y >= y2)
            p1 = lerpY(p0, p1, y2);
        if (clipped.empty() || p0 != clipped.back().back()) clipped.push_back({p0});
        clipped.back().push_back(p1);
    }
    return clipped;
}

// GL JS's PathInterpolator: positions along a polyline, inset by `padding` at both ends.
class PathInterpolator {
public:
    PathInterpolator(const std::vector<Point<float>>& points_, float padding_)
        : points(points_) {
        distances.reserve(points.size());
        distances.push_back(0);
        for (std::size_t i = 1; i < points.size(); i++) {
            distances.push_back(distances.back() + util::dist<float>(points[i], points[i - 1]));
        }
        length = distances.back();
        padding = std::min(padding_, length * 0.5f);
        paddedLength = length - padding * 2;
    }

    Point<float> lerp(float t) const {
        if (points.size() == 1) return points[0];
        const float target = std::clamp(t, 0.0f, 1.0f) * paddedLength + padding;
        std::size_t index = 1;
        while (index + 1 < distances.size() && distances[index] < target) index++;
        const float segment = distances[index] - distances[index - 1];
        const float segmentT = segment > 0 ? (target - distances[index - 1]) / segment : 0;
        return points[index - 1] * (1 - segmentT) + points[index] * segmentT;
    }

    float length = 0;
    float paddedLength = 0;

private:
    const std::vector<Point<float>>& points;
    std::vector<float> distances;
    float padding = 0;
};

// GL JS's pathSlicedToLongestUnoccluded.
std::vector<ProjectedTilePoint> longestUnoccluded(const std::vector<ProjectedTilePoint>& path) {
    std::size_t bestStart = 0;
    std::size_t bestLength = 0;
    std::size_t start = 0;
    std::size_t length = 0;
    for (std::size_t i = 0; i < path.size(); i++) {
        if (path[i].occluded) {
            start = i + 1;
            length = 0;
        } else if (++length > bestLength) {
            bestLength = length;
            bestStart = start;
        }
    }
    return {path.begin() + bestStart, path.begin() + bestStart + bestLength};
}

} // namespace

// GL JS's placeCollisionCircles: circles laid along the label's projected path, offset with the text, in the viewport.
PlacedFeatureResult CollisionIndex::placeLineFeature(
    const CollisionFeature& feature,
    const Point<float> translation,
    const TileProjector& tileProjector,
    const LabelPlaneProjector& labelPlane,
    const float textPixelRatio,
    const PlacedSymbol& symbol,
    const float scale,
    const float fontSize,
    const bool allowOverlap,
    const bool pitchWithMap,
    const bool collisionDebug,
    const std::optional<CollisionBoundaries>& avoidEdges,
    const std::optional<std::function<bool(const RefIndexedSubfeature&)>>& collisionGroupPredicate,
    std::vector<ProjectedCollisionBox>& projectedBoxes,
    const SymbolElevationFn* getElevation,
    std::vector<ProjectedCollisionBox>* debugCircles) {
    assert(feature.alongLine);
    assert(projectedBoxes.empty());
    if (collisionDebug && debugCircles) {
        debugCircles->clear();
        placeStaticLineCircles(feature,
                               translation,
                               tileProjector,
                               labelPlane,
                               textPixelRatio,
                               symbol,
                               scale,
                               fontSize,
                               true,
                               pitchWithMap,
                               true,
                               std::nullopt,
                               std::nullopt,
                               *debugCircles,
                               getElevation);
    }

    const auto tileUnitAnchorPoint = symbol.anchorPoint;
    const auto anchor = projectAndGetPerspectiveRatio(tileProjector, tileUnitAnchorPoint, getElevation);
    if (anchor.occluded) {
        return {.placed = false, .offscreen = false, .occluded = true};
    }
    const float perspectiveRatio = anchor.perspectiveRatio;
    const float labelPlaneFontSize = pitchWithMap ? fontSize *
                                                        static_cast<float>(tileProjector.pitchedTextCorrection(
                                                            {tileUnitAnchorPoint.x, tileUnitAnchorPoint.y})) /
                                                        perspectiveRatio
                                                  : fontSize * perspectiveRatio;
    const float fontScale = labelPlaneFontSize / util::ONE_EM;

    const auto projectedLabelPlaneAnchor = labelPlane.project(tileUnitAnchorPoint).point;
    LineProjectionCache projections;
    projections.reset(symbol.line.size());
    const auto firstAndLastGlyph = placeFirstAndLastGlyph(
        fontScale,
        symbol.lineOffset[0] * fontScale,
        symbol.lineOffset[1] * fontScale,
        /*flip*/ false,
        {static_cast<float>(projectedLabelPlaneAnchor.x), static_cast<float>(projectedLabelPlaneAnchor.y)},
        tileUnitAnchorPoint,
        symbol,
        labelPlane,
        projections,
        /*return tile distance*/ false,
        /*return path*/ true);

    bool collisionDetected = false;
    bool inGrid = false;
    bool entirelyOffscreen = true;

    if (firstAndLastGlyph) {
        const float radius = (feature.circleDiameter * 0.5f * perspectiveRatio + feature.circlePadding) *
                             textPixelRatio;

        // The path from the first glyph to the last, without the anchor both halves start at.
        const auto& firstPath = firstAndLastGlyph->first.path;
        const auto& lastPath = firstAndLastGlyph->second.path;
        std::vector<Point<float>> path;
        path.reserve(firstPath.size() + lastPath.size());
        for (std::size_t i = firstPath.size(); i-- > 1;) path.push_back(firstPath[i]);
        for (std::size_t i = 1; i < lastPath.size(); i++) path.push_back(lastPath[i]);

        if (pitchWithMap) {
            std::vector<ProjectedTilePoint> screenPath;
            screenPath.reserve(path.size());
            for (const auto& point : path) screenPath.push_back(labelPlane.toScreen(point));
            screenPath = longestUnoccluded(screenPath);
            path.clear();
            // Behind the camera at a steep pitch: no circles at all.
            if (std::ranges::none_of(screenPath, [](const auto& p) { return p.signedDistanceFromCamera <= 0; })) {
                for (const auto& p : screenPath) {
                    path.emplace_back(static_cast<float>(p.point.x), static_cast<float>(p.point.y));
                }
            }
        }

        std::vector<std::vector<Point<float>>> segments;
        if (!path.empty()) {
            Point<float> minPoint = path.front();
            Point<float> maxPoint = path.front();
            for (const auto& p : path) {
                minPoint = {std::min(minPoint.x, p.x), std::min(minPoint.y, p.y)};
                maxPoint = {std::max(maxPoint.x, p.x), std::max(maxPoint.y, p.y)};
            }
            if (minPoint.x >= -viewportPadding && maxPoint.x <= screenRightBoundary && minPoint.y >= -viewportPadding &&
                maxPoint.y <= screenBottomBoundary) {
                segments.push_back(std::move(path));
            } else if (!(maxPoint.x < -viewportPadding || minPoint.x > screenRightBoundary ||
                         maxPoint.y < -viewportPadding || minPoint.y > screenBottomBoundary)) {
                segments = clipPath(
                    path, -viewportPadding, -viewportPadding, screenRightBoundary, screenBottomBoundary);
            }
        }

        // Tolerate a slightly longer distance than one diameter between two adjacent circles
        const float circleDistance = radius * 2.5f;
        for (const auto& segment : segments) {
            const PathInterpolator interpolator(segment, radius * 0.25f);
            const int numCircles = interpolator.length <= 0.5f * radius
                                       ? 1
                                       : static_cast<int>(std::ceil(interpolator.paddedLength / circleDistance)) + 1;
            for (int i = 0; i < numCircles; i++) {
                const float t = static_cast<float>(i) / static_cast<float>(std::max(numCircles - 1, 1));
                const Point<float> position = interpolator.lerp(t);
                const float centerX = position.x + viewportPadding;
                const float centerY = position.y + viewportPadding;
                projectedBoxes.emplace_back(centerX, centerY, radius);

                const CollisionBoundaries bounds{
                    centerX - radius, centerY - radius, centerX + radius, centerY + radius};
                entirelyOffscreen &= isOffscreen(bounds);
                inGrid |= isInsideGrid(bounds);

                if ((avoidEdges && !isInsideTile(bounds, *avoidEdges)) ||
                    (!allowOverlap && collisionGrid.hitTest(projectedBoxes.back().circle(), collisionGroupPredicate))) {
                    collisionDetected = true;
                    if (!collisionDebug) {
                        projectedBoxes.clear();
                        return {.placed = false, .offscreen = false};
                    }
                }
            }
        }
    }

    if ((!collisionDebug && collisionDetected) || !inGrid || perspectiveRatio < perspectiveRatioCutoff) {
        projectedBoxes.clear();
    }
    return {.placed = !projectedBoxes.empty() && !collisionDetected, .offscreen = entirelyOffscreen};
}

PlacedFeatureResult CollisionIndex::placeStaticLineCircles(
    const CollisionFeature& feature,
    const Point<float> translation,
    const TileProjector& tileProjector,
    const LabelPlaneProjector& labelPlane,
    const float textPixelRatio,
    const PlacedSymbol& symbol,
    const float scale,
    const float fontSize,
    const bool allowOverlap,
    const bool pitchWithMap,
    const bool collisionDebug,
    const std::optional<CollisionBoundaries>& avoidEdges,
    const std::optional<std::function<bool(const RefIndexedSubfeature&)>>& collisionGroupPredicate,
    std::vector<ProjectedCollisionBox>& projectedBoxes,
    const SymbolElevationFn* getElevation) {
    assert(feature.alongLine);
    assert(projectedBoxes.empty());
    const auto tileUnitAnchorPoint = symbol.anchorPoint;
    const auto anchor = projectAndGetPerspectiveRatio(tileProjector, tileUnitAnchorPoint, getElevation);
    if (anchor.occluded) {
        return {.placed = false, .offscreen = false, .occluded = true};
    }
    const auto projectedAnchor = std::make_pair(anchor.perspectiveRatio, anchor.signedDistanceFromCamera);

    const float correctedFontSize = pitchWithMap ? fontSize * static_cast<float>(tileProjector.pitchedTextCorrection(
                                                                  {tileUnitAnchorPoint.x, tileUnitAnchorPoint.y}))
                                                 : fontSize;
    const float fontScale = correctedFontSize / 24;
    const float lineOffsetX = symbol.lineOffset[0] * correctedFontSize;
    const float lineOffsetY = symbol.lineOffset[1] * correctedFontSize;

    const auto projectedLabelPlaneAnchor = labelPlane.project(tileUnitAnchorPoint).point;
    const Point<float> labelPlaneAnchorPoint{static_cast<float>(projectedLabelPlaneAnchor.x),
                                             static_cast<float>(projectedLabelPlaneAnchor.y)};

    LineProjectionCache projections;
    projections.reset(symbol.line.size());
    const auto firstAndLastGlyph = placeFirstAndLastGlyph(fontScale,
                                                          lineOffsetX,
                                                          lineOffsetY,
                                                          /*flip*/ false,
                                                          labelPlaneAnchorPoint,
                                                          tileUnitAnchorPoint,
                                                          symbol,
                                                          labelPlane,
                                                          projections,
                                                          /*return tile distance*/ true);

    bool collisionDetected = false;
    bool inGrid = false;
    bool entirelyOffscreen = true;

    const auto tileToViewport = projectedAnchor.first * textPixelRatio;
    // pixelsToTileUnits is used for translating line geometry to tile units
    // ... so we care about 'scale' but not 'perspectiveRatio'
    // equivalent to pixel_to_tile_units
    const auto pixelsToTileUnits = 1 / (textPixelRatio * scale);

    float firstTileDistance = 0.f;
    float lastTileDistance = 0.f;
    if (firstAndLastGlyph) {
        firstTileDistance = approximateTileDistance(*firstAndLastGlyph->first.tileDistance,
                                                    firstAndLastGlyph->first.angle,
                                                    pixelsToTileUnits,
                                                    projectedAnchor.second,
                                                    pitchWithMap);
        lastTileDistance = approximateTileDistance(*firstAndLastGlyph->second.tileDistance,
                                                   firstAndLastGlyph->second.angle,
                                                   pixelsToTileUnits,
                                                   projectedAnchor.second,
                                                   pitchWithMap);
    }

    bool previousCirclePlaced = false;
    projectedBoxes.resize(feature.boxes.size());
    for (size_t i = 0; i < feature.boxes.size(); i++) {
        const CollisionBox& circle = feature.boxes[i];
        const float boxSignedDistanceFromAnchor = circle.signedDistanceFromAnchor;
        if (!firstAndLastGlyph || (boxSignedDistanceFromAnchor < -firstTileDistance) ||
            (boxSignedDistanceFromAnchor > lastTileDistance)) {
            // The label either doesn't fit on its line or we
            // don't need to use this circle because the label
            // doesn't extend this far. Either way, mark the circle unused.
            previousCirclePlaced = false;
            continue;
        }

        const auto projectedPoint = projectPoint(tileProjector, circle.anchor + translation, getElevation);
        const float tileUnitRadius = (circle.x2 - circle.x1) / 2;
        const float radius = tileUnitRadius * tileToViewport;

        if (previousCirclePlaced) {
            const ProjectedCollisionBox& previousCircle = projectedBoxes[i - 1];
            assert(previousCircle.isCircle());
            const auto& previousCenter = previousCircle.circle().center;
            const float dx = projectedPoint.x - previousCenter.x;
            const float dy = projectedPoint.y - previousCenter.y;
            // The circle edges touch when the distance between their centers is
            // 2x the radius When the distance is 1x the radius, they're doubled
            // up, and we could remove every other circle while keeping them all
            // in touch. We actually start removing circles when the distance is
            // √2x the radius:
            //  thinning the number of circles as much as possible is a major
            //  performance win, and the small gaps introduced don't make a very
            //  noticeable difference.
            const bool placedTooDensely = radius * radius * 2 > dx * dx + dy * dy;
            if (placedTooDensely) {
                const bool atLeastOneMoreCircle = (i + 1) < feature.boxes.size();
                if (atLeastOneMoreCircle) {
                    const CollisionBox& nextCircle = feature.boxes[i + 1];
                    const float nextBoxDistanceFromAnchor = nextCircle.signedDistanceFromAnchor;
                    if ((nextBoxDistanceFromAnchor > -firstTileDistance) &&
                        (nextBoxDistanceFromAnchor < lastTileDistance)) {
                        // Hide significantly overlapping circles, unless this
                        // is the last one we can use, in which case we want to
                        // keep it in place even if it's tightly packed with the
                        // one before it.
                        previousCirclePlaced = false;
                        continue;
                    }
                }
            }
        }

        previousCirclePlaced = true;

        CollisionBoundaries collisionBoundaries{{projectedPoint.x - radius,
                                                 projectedPoint.y - radius,
                                                 projectedPoint.x + radius,
                                                 projectedPoint.y + radius}};

        projectedBoxes[i] = ProjectedCollisionBox{projectedPoint.x, projectedPoint.y, radius};

        entirelyOffscreen &= isOffscreen(collisionBoundaries);
        inGrid |= isInsideGrid(collisionBoundaries);

        if ((avoidEdges && !isInsideTile(collisionBoundaries, *avoidEdges)) ||
            (!allowOverlap && collisionGrid.hitTest(projectedBoxes[i].circle(), collisionGroupPredicate))) {
            if (!collisionDebug) {
                return {.placed = false, .offscreen = false};
            } else {
                // Don't early exit if we're showing the debug circles because
                // we still want to calculate which circles are in use
                collisionDetected = true;
            }
        }
    }

    return {.placed = !collisionDetected && firstAndLastGlyph && inGrid &&
                      anchor.perspectiveRatio >= perspectiveRatioCutoff,
            .offscreen = entirelyOffscreen};
}

void CollisionIndex::insertFeature(const CollisionFeature& feature,
                                   const std::vector<ProjectedCollisionBox>& projectedBoxes,
                                   bool ignorePlacement,
                                   uint32_t bucketInstanceId,
                                   uint16_t collisionGroupId) {
    if (feature.alongLine) {
        for (auto& circle : projectedBoxes) {
            if (!circle.isCircle()) {
                continue;
            }

            if (ignorePlacement) {
                ignoredGrid.insert(IndexedSubfeature{feature.indexedFeature, bucketInstanceId, collisionGroupId},
                                   circle.circle());
            } else {
                collisionGrid.insert(IndexedSubfeature{feature.indexedFeature, bucketInstanceId, collisionGroupId},
                                     circle.circle());
            }
        }
    } else if (!projectedBoxes.empty()) {
        assert(projectedBoxes.size() == 1);
        auto& box = projectedBoxes[0];
        assert(box.isBox());
        if (ignorePlacement) {
            ignoredGrid.insert(IndexedSubfeature{feature.indexedFeature, bucketInstanceId, collisionGroupId},
                               box.box());
        } else {
            collisionGrid.insert(IndexedSubfeature{feature.indexedFeature, bucketInstanceId, collisionGroupId},
                                 box.box());
        }
    }
}

bool polygonIntersectsBox(const LineString<float>& polygon, const GridIndex<IndexedSubfeature>::BBox& bbox) {
    // This is just a wrapper that allows us to use the integer-based
    // util::polygonIntersectsPolygon Conversion limits our query accuracy to
    // single-pixel resolution
    GeometryCoordinates integerPolygon;
    for (const auto& point : polygon) {
        integerPolygon.push_back(convertPoint<int16_t>(point));
    }
    auto minX1 = static_cast<int16_t>(bbox.min.x);
    auto maxY1 = static_cast<int16_t>(bbox.max.y);
    auto minY1 = static_cast<int16_t>(bbox.min.y);
    auto maxX1 = static_cast<int16_t>(bbox.max.x);

    auto bboxPoints = GeometryCoordinates{{minX1, minY1}, {maxX1, minY1}, {maxX1, maxY1}, {minX1, maxY1}};

    return util::polygonIntersectsPolygon(integerPolygon, bboxPoints);
}

std::unordered_map<uint32_t, std::vector<IndexedSubfeature>> CollisionIndex::queryRenderedSymbols(
    const ScreenLineString& queryGeometry) const {
    std::unordered_map<uint32_t, std::vector<IndexedSubfeature>> result;
    if (queryGeometry.empty() || (collisionGrid.empty() && ignoredGrid.empty())) {
        return result;
    }

    LineString<float> gridQuery;
    for (const auto& point : queryGeometry) {
        gridQuery.emplace_back(static_cast<float>(point.x) + viewportPadding,
                               static_cast<float>(point.y) + viewportPadding);
    }

    auto envelope = mapbox::geometry::envelope(gridQuery);

    using QueryResult = std::pair<IndexedSubfeature, GridIndex<IndexedSubfeature>::BBox>;

    std::vector<QueryResult> features = collisionGrid.queryWithBoxes(envelope);
    std::vector<QueryResult> ignoredFeatures = ignoredGrid.queryWithBoxes(envelope);
    features.insert(features.end(),
                    std::make_move_iterator(ignoredFeatures.begin()),
                    std::make_move_iterator(ignoredFeatures.end()));

    mln::unordered_map<uint32_t, mln::unordered_set<size_t>> seenBuckets;
    for (auto& queryResult : features) {
        auto& feature = queryResult.first;
        auto& bbox = queryResult.second;

        // Skip already seen features.
        auto& seenFeatures = seenBuckets[feature.getBucketInstanceId()];
        if (seenFeatures.contains(feature.getIndex())) continue;

        if (!polygonIntersectsBox(gridQuery, bbox)) {
            continue;
        }

        seenFeatures.insert(feature.getIndex());
        result[feature.getBucketInstanceId()].push_back(feature);
    }

    return result;
}

// On 3D terrain a point is projected at the terrain elevation (exaggerated metres, as the elevated symbol
// vertices are), so the boxes are laid out where the label is drawn rather than at sea level.
namespace {
double elevationAt(const Point<float>& point, const SymbolElevationFn* getElevation) {
    return getElevation ? (*getElevation)(point) : 0.0;
}
} // namespace

CollisionIndex::ProjectedAnchor CollisionIndex::projectAndGetPerspectiveRatio(
    const TileProjector& tileProjector, const Point<float>& point, const SymbolElevationFn* getElevation) const {
    return toViewport(tileProjector.project({point.x, point.y}, elevationAt(point, getElevation)));
}

CollisionIndex::ProjectedAnchor CollisionIndex::toViewport(const ProjectedTilePoint& projected) const {
    const auto size = transformState.getSize();
    const auto distance = static_cast<float>(projected.signedDistanceFromCamera);
    return {.point = Point<float>(static_cast<float>(((projected.point.x + 1) / 2) * size.width + viewportPadding),
                                  static_cast<float>(((-projected.point.y + 1) / 2) * size.height + viewportPadding)),
            // See perspective ratio comment in symbol_sdf.vertex
            // We're doing collision detection in viewport space so we need
            // to scale down boxes in the distance
            .perspectiveRatio = 0.5f + 0.5f * transformState.getCameraToCenterDistance() / distance,
            .signedDistanceFromCamera = distance,
            .occluded = projected.occluded};
}

Point<float> CollisionIndex::projectPoint(const TileProjector& tileProjector,
                                          const Point<float>& point,
                                          const SymbolElevationFn* getElevation) const {
    const auto projected = tileProjector.project({point.x, point.y}, elevationAt(point, getElevation));
    const auto size = transformState.getSize();
    return Point<float>{static_cast<float>((((projected.point.x + 1) / 2) * size.width) + viewportPadding),
                        static_cast<float>((((-projected.point.y + 1) / 2) * size.height) + viewportPadding)};
}

Point<float> CollisionIndex::projectPoint(const mat4& posMatrix, const Point<float>& point) const {
    vec4 p = {{point.x, point.y, 0, 1}};
    matrix::transformMat4(p, p, posMatrix);
    auto size = transformState.getSize();
    return Point<float>{static_cast<float>((((p[0] / p[3] + 1) / 2) * size.width) + viewportPadding),
                        static_cast<float>((((-p[1] / p[3] + 1) / 2) * size.height) + viewportPadding)};
}

CollisionBoundaries CollisionIndex::getProjectedCollisionBoundaries(const mat4& posMatrix,
                                                                    Point<float> shift,
                                                                    float textPixelRatio,
                                                                    const CollisionBox& box,
                                                                    const SymbolElevationFn* getElevation) const {
    vec4 p = {{box.anchor.x, box.anchor.y, elevationAt(box.anchor, getElevation), 1}};
    matrix::transformMat4(p, p, posMatrix);
    const ProjectedTilePoint projected{
        .point = {p[0] / p[3], p[1] / p[3]}, .signedDistanceFromCamera = p[3], .occluded = false};
    return getProjectedCollisionBoundaries(toViewport(projected), shift, textPixelRatio, box);
}

CollisionBoundaries CollisionIndex::getProjectedCollisionBoundaries(const ProjectedAnchor& projectedPoint,
                                                                    Point<float> shift,
                                                                    float textPixelRatio,
                                                                    const CollisionBox& box) const {
    const float tileToViewport = textPixelRatio * projectedPoint.perspectiveRatio;
    return CollisionBoundaries{{
        (box.x1 + shift.x) * tileToViewport + projectedPoint.point.x,
        (box.y1 + shift.y) * tileToViewport + projectedPoint.point.y,
        (box.x2 + shift.x) * tileToViewport + projectedPoint.point.x,
        (box.y2 + shift.y) * tileToViewport + projectedPoint.point.y,
    }};
}

CollisionIndex::ProjectedBox CollisionIndex::projectCollisionBox(const CollisionBox& box,
                                                                 const float tileToViewport,
                                                                 const float scale,
                                                                 const TileProjector& tileProjector,
                                                                 const bool pitchWithMap,
                                                                 const bool rotateWithMap,
                                                                 const ProjectedAnchor& projectedPoint,
                                                                 const std::optional<Point<float>> shift,
                                                                 const Point<float> translation) const {
    const Point<float> anchor = box.anchor + translation;
    // These vectors hold for screen-space texts aligned with the viewport and for pitched texts aligned with the map.
    Point<float> vecEast{1, 0};
    Point<float> vecSouth{0, 1};

    if (rotateWithMap && !pitchWithMap) {
        // Screen-space texts that stay east-west aligned.
        const auto projectedEast = projectAndGetPerspectiveRatio(tileProjector, {anchor.x + 1, anchor.y});
        const float toEastX = projectedEast.point.x - projectedPoint.point.x;
        const float toEastY = projectedEast.point.y - projectedPoint.point.y;
        const float angle = std::atan(toEastY / toEastX) + (toEastX < 0 ? std::numbers::pi_v<float> : 0.f);
        vecEast = {std::cos(angle), std::sin(angle)};
        vecSouth = {-std::sin(angle), std::cos(angle)};
    } else if (!rotateWithMap && pitchWithMap) {
        // Pitched texts that stay aligned with the viewport's X axis.
        vec2 east;
        vec2 south;
        getTileSkewVectors(transformState, east, south);
        vecEast = {static_cast<float>(east[0]), static_cast<float>(east[1])};
        vecSouth = {static_cast<float>(south[0]), static_cast<float>(south[1])};
    }

    Point<float> basePoint = projectedPoint.point;
    float distanceMultiplier = tileToViewport;

    if (pitchWithMap) {
        // Offsets are in tile units for pitched boxes.
        basePoint = anchor;
        distanceMultiplier = static_cast<float>(1.0 / scale *
                                                tileProjector.pitchedTextCorrection({anchor.x, anchor.y}));
        // The shader scales the label by the perspective ratio; variable anchors already account for it.
        if (!shift) {
            const float distanceRatio = projectedPoint.signedDistanceFromCamera /
                                        transformState.getCameraToCenterDistance();
            distanceMultiplier *= std::clamp(0.5f + 0.5f * distanceRatio, 0.0f, 4.0f);
        }
    }

    if (shift) {
        basePoint += vecEast * (shift->x * distanceMultiplier) + vecSouth * (shift->y * distanceMultiplier);
    }

    const float xMin = box.x1 * distanceMultiplier;
    const float xMax = box.x2 * distanceMultiplier;
    const float xHalf = (xMin + xMax) / 2;
    const float yMin = box.y1 * distanceMultiplier;
    const float yMax = box.y2 * distanceMultiplier;
    const float yHalf = (yMin + yMax) / 2;

    // 0--1--2
    // |     |
    // 7     3
    // |     |
    // 6--5--4
    const std::array<Point<float>, 8> offsets = {{{xMin, yMin},
                                                  {xHalf, yMin},
                                                  {xMax, yMin},
                                                  {xMax, yHalf},
                                                  {xMax, yMax},
                                                  {xHalf, yMax},
                                                  {xMin, yMax},
                                                  {xMin, yHalf}}};

    bool anyPointVisible = !pitchWithMap;
    CollisionBoundaries bounds = {{std::numeric_limits<float>::infinity(),
                                   std::numeric_limits<float>::infinity(),
                                   -std::numeric_limits<float>::infinity(),
                                   -std::numeric_limits<float>::infinity()}};
    for (const auto& offset : offsets) {
        Point<float> point = basePoint + vecEast * offset.x + vecSouth * offset.y;
        if (pitchWithMap) {
            const auto projected = projectAndGetPerspectiveRatio(tileProjector, point);
            anyPointVisible = anyPointVisible || !projected.occluded;
            point = projected.point;
        }
        bounds[0] = std::min(bounds[0], point.x);
        bounds[1] = std::min(bounds[1], point.y);
        bounds[2] = std::max(bounds[2], point.x);
        bounds[3] = std::max(bounds[3], point.y);
    }

    return {.boundaries = bounds, .allPointsOccluded = !anyPointVisible};
}

} // namespace mln
