#include <mln/test/util.hpp>
#include <mln/test/stub_geometry_tile_feature.hpp>

#include <mln/renderer/buckets/line_bucket.hpp>
#include <mln/renderer/property_evaluation_parameters.hpp>
#include <mln/style/conversion/json.hpp>
#include <mln/style/conversion/property_value.hpp>
#include <mln/style/layers/line_layer.hpp>
#include <mln/style/layers/line_layer_impl.hpp>
#include <mln/style/layers/line_layer_properties.hpp>

#include <algorithm>
#include <set>

using namespace mln;
using namespace mln::style;

namespace {

PropertyValue<float> parseOffset(const std::string& json) {
    conversion::Error error;
    const auto value = conversion::convertJSON<PropertyValue<float>>(json, error, true, false);
    EXPECT_TRUE(value) << error.message;
    return value ? *value : PropertyValue<float>();
}

std::unique_ptr<LineBucket> makeBucket(const LineLayer& layer, float zoom = 10) {
    const auto impl = staticImmutableCast<LineLayer::Impl>(layer.baseImpl);
    const std::map<std::string, Immutable<LayerProperties>> properties{
        {"line", makeMutable<LineLayerProperties>(impl)}};
    return std::make_unique<LineBucket>(impl->layout.evaluate(PropertyEvaluationParameters(zoom)), properties, zoom, 1);
}

std::unique_ptr<LineBucket> makeBucket(const PropertyValue<float>& offset, bool dashed = false) {
    LineLayer layer("line", "source");
    layer.setLineOffset(offset);
    if (dashed) {
        layer.setLineDasharray(std::vector<float>{2, 2});
    }
    return makeBucket(layer);
}

void addLine(LineBucket& bucket, GeometryCoordinates line, PropertyMap properties = {}) {
    const GeometryCollection geometry{std::move(line)};
    const StubGeometryTileFeature feature{{}, FeatureType::LineString, geometry.clone(), std::move(properties)};
    bucket.addFeature(feature, geometry, {}, PatternLayerMap(), 0, CanonicalTileID(10, 0, 0));
}

std::vector<float> offsets(const LineBucket& bucket) {
    std::vector<float> result;
    for (std::size_t i = 0; i < bucket.sharedExtVertices->elements(); ++i) {
        result.push_back(bucket.sharedExtVertices->at(i).a1[0]);
    }
    return result;
}

const auto bowRamp = R"(["interpolate", ["linear"], ["line-progress"], 0, 0, 0.5, 60, 1, 0])";

} // namespace

TEST(LineBucket, VariableOffsetDetection) {
    EXPECT_FALSE(makeBucket(PropertyValue<float>(4))->sharedExtVertices);
    EXPECT_FALSE(makeBucket(parseOffset(R"(["interpolate", ["linear"], ["zoom"], 0, 0, 10, 4])"))->sharedExtVertices);
    EXPECT_FALSE(makeBucket(parseOffset(R"(["get", "offset"])"))->sharedExtVertices);
    EXPECT_TRUE(makeBucket(parseOffset(bowRamp))->sharedExtVertices);
    EXPECT_TRUE(makeBucket(parseOffset(R"(["step", ["line-progress"], -4, 0.5, 4])"))->sharedExtVertices);
}

TEST(LineBucket, VariableOffsetFollowsClipTags) {
    auto bucket = makeBucket(parseOffset(bowRamp));
    addLine(*bucket, {{0, 0}, {2000, 0}, {4000, 0}}, {{"mapbox_clip_start", 0.0}, {"mapbox_clip_end", 1.0}});

    const auto values = offsets(*bucket);
    ASSERT_EQ(bucket->vertices.elements(), values.size());
    EXPECT_FLOAT_EQ(0, values.front());
    EXPECT_FLOAT_EQ(0, values.back());
    EXPECT_GT(*std::ranges::max_element(values), 30);
}

TEST(LineBucket, VariableOffsetUsesTheWholeLineProgress) {
    // The second half of a line, as a tile holding only that half sees it, continues the ramp.
    auto bucket = makeBucket(parseOffset(R"(["interpolate", ["linear"], ["line-progress"], 0, 0, 1, 60])"));
    addLine(*bucket, {{0, 0}, {2000, 0}}, {{"mapbox_clip_start", 0.5}, {"mapbox_clip_end", 1.0}});

    const auto values = offsets(*bucket);
    EXPECT_FLOAT_EQ(30, values.front());
    EXPECT_FLOAT_EQ(60, values.back());
}

TEST(LineBucket, VariableOffsetEasesOverALineWithoutClipTags) {
    auto bucket = makeBucket(parseOffset(R"(["interpolate", ["linear"], ["line-progress"], 0, 0, 1, 60])"));
    addLine(*bucket, {{0, 0}, {2000, 0}, {2000, 2000}});

    const auto values = offsets(*bucket);
    ASSERT_EQ(bucket->vertices.elements(), values.size());
    EXPECT_FLOAT_EQ(0, *std::ranges::min_element(values));
    EXPECT_FLOAT_EQ(60, *std::ranges::max_element(values));
}

TEST(LineBucket, DashedOffsetLineStoresHowMuchShorterItIsInsideATurn) {
    auto bucket = makeBucket(PropertyValue<float>(4), true);
    addLine(*bucket, {{0, 0}, {1000, 0}, {1000, 1000}});

    // Offsetting a right angle to the inside cuts one offset off each of its two segments. The vertices around the
    // corner move with it, so the line shortens at the corner and again at the far end.
    const std::vector<float> expected{0, 0, -1, -1, -1, -1, -1, -1, -2, -2};
    ASSERT_TRUE(bucket->sharedOffsetDistances);
    ASSERT_EQ(expected.size(), bucket->sharedOffsetDistances->elements());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_NEAR(expected[i], bucket->sharedOffsetDistances->at(i).a1[0], 1e-6) << i;
    }
}

TEST(LineBucket, OffsetDistancesOnlyForDashedOffsetLines) {
    EXPECT_FALSE(makeBucket(PropertyValue<float>(0), true)->sharedOffsetDistances);
    EXPECT_FALSE(makeBucket(PropertyValue<float>(4))->sharedOffsetDistances);
    EXPECT_TRUE(makeBucket(PropertyValue<float>(4), true)->sharedOffsetDistances);
}

TEST(LineBucket, RoundsPolygonOutlines) {
    const auto vertexCount = [](float distance, FeatureType type) {
        LineLayer layer("line", "source");
        layer.setLineRoundedCornerDistance(distance);
        auto bucket = makeBucket(layer, 16);

        const GeometryCollection square{{{0, 0}, {4096, 0}, {4096, 4096}, {0, 4096}, {0, 0}}};
        const StubGeometryTileFeature feature{{}, type, square.clone(), {}};
        bucket->addFeature(feature, square, {}, PatternLayerMap(), 0, CanonicalTileID(16, 0, 0));
        return bucket->vertices.elements();
    };

    EXPECT_GT(vertexCount(1.5f, FeatureType::Polygon), vertexCount(0, FeatureType::Polygon));
    EXPECT_EQ(vertexCount(1.5f, FeatureType::LineString), vertexCount(0, FeatureType::LineString));
}

TEST(LineBucket, ElevationProfilePacksHeightsAndDirection) {
    LineLayer layer("line", "source");
    conversion::Error error;
    const auto profile = conversion::convertJSON<PropertyValue<std::string>>(R"(["get", "z"])", error, true, false);
    ASSERT_TRUE(profile) << error.message;
    layer.setLineElevationProfile(*profile);
    auto bucket = makeBucket(layer);
    ASSERT_TRUE(bucket->isElevated());
    ASSERT_TRUE(bucket->sharedExtVertices);

    // A 3 m deck over the east half of tile 10/0/0, whose centre is at -179.8242188, 85.0359415
    addLine(*bucket, {{0, 4096}, {8192, 4096}}, {{"z", std::string("-1798242188,850359415,30,1757812,0,30")}});
    ASSERT_EQ(bucket->sharedExtVertices->elements(), bucket->vertices.elements());
    // Cut every 128 tile units, so the line follows the terrain off the drape
    EXPECT_GE(bucket->vertices.elements(), 2u * 64);
    std::set<float> heights;
    for (std::size_t i = 0; i < bucket->sharedExtVertices->elements(); ++i) {
        const auto& elevation = bucket->sharedExtVertices->at(i).a2;
        heights.insert(elevation[0]);
        EXPECT_EQ(elevation[1], elevation[0] == 0 ? 1.0f : 0.0f);
        EXPECT_FLOAT_EQ(elevation[2], 1);
        EXPECT_NEAR(elevation[3], 0, 1e-6);
    }
    EXPECT_EQ(heights, (std::set<float>{0, 3}));
}

TEST(LineBucket, FlatLineHasNoExtBuffer) {
    LineLayer layer("line", "source");
    auto bucket = makeBucket(layer);
    EXPECT_FALSE(bucket->isElevated());
    EXPECT_FALSE(bucket->sharedExtVertices);
}

TEST(LineBucket, OccludedLineIsCutFinelyOnTheGround) {
    LineLayer layer("line", "source");
    layer.setLineOcclusionOpacity(0.5f);
    const auto impl = staticImmutableCast<LineLayer::Impl>(layer.baseImpl);
    auto properties = makeMutable<LineLayerProperties>(impl);
    properties->evaluated = impl->paint.untransitioned().evaluate(PropertyEvaluationParameters(10));
    LineBucket bucket(
        impl->layout.evaluate(PropertyEvaluationParameters(10)), {{"line", std::move(properties)}}, 10, 1);
    EXPECT_FALSE(bucket.isElevated());
    ASSERT_TRUE(bucket.isOccluded());
    ASSERT_TRUE(bucket.sharedExtVertices);

    addLine(bucket, {{0, 4096}, {8192, 4096}}, {});
    ASSERT_EQ(bucket.sharedExtVertices->elements(), bucket.vertices.elements());
    EXPECT_GE(bucket.vertices.elements(), 2u * 64);
    for (std::size_t i = 0; i < bucket.sharedExtVertices->elements(); ++i) {
        const auto& elevation = bucket.sharedExtVertices->at(i).a2;
        EXPECT_EQ(elevation[0], 0.0f);
        EXPECT_EQ(elevation[1], 1.0f);
    }
}
