#include <mln/test/stub_file_source.hpp>
#include <mln/test/util.hpp>

#include <mln/decks/elevated_lines.hpp>
#include <mln/style/layer.hpp>
#include <mln/style/style.hpp>
#include <mln/util/run_loop.hpp>

using namespace mln;
using namespace mln::decks;

TEST(ElevatedLines, AreTheCyclingWaysAndTheTransitRibbonsTiledOrCopiedOut) {
    EXPECT_TRUE(elevatesLine(
        {.id = "Cycling lane left bridge", .type = "line", .source = "detail", .sourceLayer = "bicycle_ways"}));
    EXPECT_TRUE(elevatesLine({.id = "portolan-ribbon-steady-nyc",
                              .type = "line",
                              .source = "portolan-tiles-nyc",
                              .sourceLayer = "ribbons"}));
}

TEST(ElevatedLines, IncludeATripLineSoTheCyclingAndTransitLinesCannotDrawOverItIn3D) {
    const LayerKind trip{.id = "trip-1-segment-0", .type = "line", .source = "trip-1-segment-0", .routeBand = true};
    EXPECT_TRUE(elevatesLine(trip));
    EXPECT_FALSE(holdsWidth(trip));
}

TEST(ElevatedLines, LeaveTheBasemapOtherOverlaysAndAnythingNotALineAlone) {
    EXPECT_FALSE(
        elevatesLine({.id = "Minor road", .type = "line", .source = "openmaptiles", .sourceLayer = "transportation"}));
    EXPECT_FALSE(elevatesLine({.id = "route-0", .type = "line", .source = "route-0"}));
    EXPECT_FALSE(elevatesLine(
        {.id = "portolan-stations", .type = "symbol", .source = "portolan-tiles-nyc", .sourceLayer = "ribbons"}));
}

TEST(ElevatedLines, HoldTheirWidthUnderTiltForTheRibbonsOnly) {
    EXPECT_TRUE(holdsWidth({.id = "portolan-ribbon-steady-nyc",
                            .type = "line",
                            .source = "portolan-tiles-nyc",
                            .sourceLayer = "ribbons"}));
    EXPECT_FALSE(holdsWidth(
        {.id = "Cycling lane left bridge", .type = "line", .source = "detail", .sourceLayer = "bicycle_ways"}));
}

TEST(ElevatedLines, SeeThroughOnlyTheDimmedRibbonCopies) {
    EXPECT_TRUE(seesThrough({.id = "portolan-ribbon-15-steady-nyc-ghost", .type = "line"}));
    EXPECT_FALSE(seesThrough({.id = "portolan-ribbon-steady-nyc", .type = "line"}));
}

TEST(ElevatedLines, StationsStandAtTheirRibbonsHeight) {
    EXPECT_TRUE(raisesSymbol({.id = "portolan-station-markers", .type = "symbol", .source = "portolan-stations"}));
    EXPECT_FALSE(raisesSymbol({.id = "Place labels", .type = "symbol", .source = "openmaptiles"}));
}

TEST(ElevatedLines, RaisedWhileActiveAndPutBackAfter) {
    util::RunLoop loop;
    style::Style style{std::make_shared<StubFileSource>(), 1.0, {Scheduler::GetBackground(), {}}};
    style.loadJSON(R"STYLE({
      "version": 8,
      "sources": {
        "detail": {"type": "vector", "tiles": ["http://example.com/{z}/{x}/{y}"]},
        "portolan-stations": {"type": "geojson", "data": {"type": "FeatureCollection", "features": []}}
      },
      "layers": [
        {"id": "Cycling lane", "type": "line", "source": "detail", "source-layer": "bicycle_ways"},
        {"id": "ribbon-ghost", "type": "line", "source": "detail", "source-layer": "ribbons"},
        {"id": "trip", "type": "line", "source": "detail", "source-layer": "trips", "metadata": {"parchment:band": "route"}},
        {"id": "Minor road", "type": "line", "source": "detail", "source-layer": "transportation"},
        {"id": "Stations", "type": "symbol", "source": "portolan-stations"}
      ]
    })STYLE");
    const auto kind = [&](const char* id, const char* property) {
        return style.getLayer(id)->getProperty(property).getKind();
    };
    using Kind = style::StyleProperty::Kind;
    std::set<std::string> raised;
    elevateLines(style, true, raised);
    EXPECT_EQ(raised, (std::set<std::string>{"Cycling lane", "ribbon-ghost", "trip", "Stations"}));
    EXPECT_EQ(kind("Cycling lane", "line-elevation-profile"), Kind::Expression);
    EXPECT_EQ(kind("Cycling lane", "line-pitch-alignment"), Kind::Undefined);
    EXPECT_EQ(kind("ribbon-ghost", "line-pitch-alignment"), Kind::Constant);
    EXPECT_EQ(kind("ribbon-ghost", "line-depth-occlusion-factor"), Kind::Constant);
    EXPECT_EQ(kind("trip", "line-elevation-profile"), Kind::Expression);
    EXPECT_EQ(kind("Minor road", "line-elevation-profile"), Kind::Undefined);
    EXPECT_EQ(kind("Stations", "symbol-height-offset"), Kind::Expression);
    EXPECT_EQ(kind("Stations", "symbol-height-anchor"), Kind::Expression);

    elevateLines(style, false, raised);
    EXPECT_TRUE(raised.empty());
    EXPECT_EQ(kind("Cycling lane", "line-elevation-profile"), Kind::Undefined);
    EXPECT_EQ(kind("ribbon-ghost", "line-pitch-alignment"), Kind::Undefined);
    EXPECT_EQ(kind("Stations", "symbol-height-anchor"), Kind::Undefined);
}
