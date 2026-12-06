#include <mln/test/stub_geometry_tile_feature.hpp>
#include <mln/test/util.hpp>

#include <mln/style/conversion/filter.hpp>
#include <mln/style/conversion/json.hpp>
#include <mln/style/conversion/property_value.hpp>
#include <mln/style/conversion/stringify.hpp>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>
#include <mln/style/conversion_impl.hpp>
#include <mln/style/filter.hpp>
#include <mln/tunnels/flat_tunnels.hpp>
#include <mln/tunnels/tunnel_build.hpp>
#include <mln/util/io.hpp>
#include <mln/util/rapidjson.hpp>

using namespace mln;
using namespace mln::style;
using namespace mln::tunnels;

namespace {

Value filterOf(const std::string& json) {
    conversion::Error error;
    const auto filter = conversion::convertJSON<Filter>(json, error);
    EXPECT_TRUE(filter) << error.message;
    return filter && *filter ? filter->serialize() : Value(NullValue());
}

std::string json(const Value& value) {
    rapidjson::StringBuffer buffer;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
    conversion::stringify(writer, value);
    return buffer.GetString();
}

/// A muted opacity as the map reads it, at a zoom on a feature with these properties
float opacity(const Value& expression, float zoom, const PropertyMap& properties) {
    conversion::Error error;
    const auto value = conversion::convertJSON<PropertyValue<float>>(json(expression), error, true, false);
    EXPECT_TRUE(value) << error.message;
    EXPECT_TRUE(value->isExpression());
    return value->asExpression().evaluate(zoom, StubGeometryTileFeature(properties), -1.0f);
}

} // namespace

// The web style's line layers, each with whether the web's isFlatTunnel takes it, dumped by running
// flat-tunnels.ts on buildMapStyle({ theme: 'light', hdRoads: true }); read here through Native's own filters
TEST(FlatTunnels, AreTheWebStylesRoadFootwayAndRailwayTunnels) {
    JSDocument fixture;
    fixture.Parse<0>(util::read_file("test/fixtures/parchment/tunnels/flat_layers.json").c_str());
    ASSERT_FALSE(fixture.HasParseError());
    std::vector<std::string> flat;
    for (const auto& layer : fixture.GetArray()) {
        const std::string id = layer["id"].GetString();
        std::string filter = "null";
        if (layer.HasMember("filter")) {
            rapidjson::StringBuffer buffer;
            rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
            layer["filter"].Accept(writer);
            filter = buffer.GetString();
        }
        const std::string sourceLayer = layer.HasMember("source-layer") ? layer["source-layer"].GetString() : "";
        const bool expected = layer["flat"].GetBool();
        EXPECT_EQ(expected, isFlatTunnel(layer["type"].GetString(), sourceLayer, filterOf(filter))) << id;
        if (expected) flat.push_back(id);
    }
    for (const auto* id : {"Footway tunnel",
                           "Railway tunnel",
                           "Tunnel",
                           "Minor rail tunnel",
                           "Minor rail hatching tunnel",
                           "Monorail"}) {
        EXPECT_NE(flat.end(), std::ranges::find(flat, id)) << id;
    }
    for (const auto* id : {"Minor rail", "Minor road", "River tunnel"}) {
        EXPECT_EQ(flat.end(), std::ranges::find(flat, id)) << id;
    }
}

TEST(FlatTunnels, TakeInACyclingMarkOnATunnelButNotOneOnAWayAtGrade) {
    EXPECT_TRUE(isFlatTunnel(
        "line", "bicycle_ways", filterOf(R"(["all", ["==", "highway", "cycleway"], ["==", "tunnel", true]])")));
    EXPECT_FALSE(
        isFlatTunnel("line", "bicycle_ways", filterOf(R"(["all", ["!=", "bridge", true], ["!=", "tunnel", true]])")));
}

TEST(FlatTunnels, FadeOutFromStreetZoomWhereTheTunnelRunsUndergroundAndStayUnderABuilding) {
    const auto muted = mutedTunnelOpacity(Value(0.6), "transportation");
    const auto z = static_cast<float>(minZoom);
    EXPECT_FLOAT_EQ(0.6f, opacity(muted, z - 1, {{"brunnel", std::string("tunnel")}, {"layer", int64_t{-1}}}));
    EXPECT_FLOAT_EQ(0.0f, opacity(muted, z, {{"brunnel", std::string("tunnel")}, {"layer", int64_t{-1}}}));
    EXPECT_FLOAT_EQ(0.6f, opacity(muted, z, {{"brunnel", std::string("tunnel")}}));
    EXPECT_FLOAT_EQ(0.6f, opacity(muted, z, {{"brunnel", std::string("tunnel")}, {"layer", int64_t{0}}}));
}

TEST(FlatTunnels, KeepTheOpacityAWayAtGradeHadAndPutOutItsTunnels) {
    const Value own = std::vector<Value>{std::string("match"),
                                         std::vector<Value>{std::string("get"), std::string("service")},
                                         std::string("yard"),
                                         0.5,
                                         1.0};
    const auto muted = mutedTunnelOpacity(own, "transportation");
    const auto z = static_cast<float>(minZoom + 1);
    EXPECT_FLOAT_EQ(0.5f, opacity(muted, z, {{"service", std::string("yard")}}));
    EXPECT_FLOAT_EQ(0.0f, opacity(muted, z, {{"brunnel", std::string("tunnel")}, {"layer", int64_t{-1}}}));
}

// A zoom curve cannot sit inside the step: the layer is drawn at full opacity below street zoom, as on the web
TEST(FlatTunnels, TakeAZoomCurvedOpacityAsFull) {
    const Value curve = std::vector<Value>{std::string("interpolate"),
                                           std::vector<Value>{std::string("linear")},
                                           std::vector<Value>{std::string("zoom")},
                                           10.0,
                                           0.2,
                                           16.0,
                                           0.8};
    EXPECT_FLOAT_EQ(1.0f, opacity(mutedTunnelOpacity(curve, "transportation"), 12, {}));
    EXPECT_FLOAT_EQ(1.0f, opacity(mutedTunnelOpacity(std::nullopt, "transportation"), 12, {}));
    // Off a basemap way, a mark on a tunnel goes either way
    EXPECT_FLOAT_EQ(0.0f, opacity(mutedTunnelOpacity(Value(0.6), "bicycle_ways"), 15, {}));
}
