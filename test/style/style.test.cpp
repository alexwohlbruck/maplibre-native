#include <chrono>
#include <mln/test/util.hpp>
#include <mln/test/stub_file_source.hpp>
#include <mln/test/fixture_log_observer.hpp>

#include <mln/style/style_impl.hpp>
#include <mln/style/observer.hpp>
#include <mln/style/image.hpp>
#include <mln/style/sources/geojson_source.hpp>
#include <mln/style/layers/line_layer_impl.hpp>
#include <mln/style/source_impl.hpp>
#include <mln/style/sources/vector_source.hpp>
#include <mln/style/layer.hpp>
#include <mln/style/layers/line_layer.hpp>
#include <mln/style/layers/symbol_layer.hpp>
#include <mln/style/sources/image_source.hpp>
#include <mln/style/sources/raster_dem_source.hpp>
#include <mln/style/sources/raster_source.hpp>
#include <mln/style/projection.hpp>
#include <mln/style/rapidjson_conversion.hpp>
#include <mln/util/exception.hpp>
#include <mln/util/io.hpp>
#include <mln/util/rapidjson.hpp>
#include <mln/util/run_loop.hpp>
#include <mln/util/client_options.hpp>

#include <memory>

#ifdef WIN32
#include <Windows.h>
#endif

using namespace mln;
using namespace mln::style;

TEST(Style, Properties) {
    util::RunLoop loop;

    auto fileSource = std::make_shared<StubFileSource>();
    Style::Impl style{fileSource, 1.0, {Scheduler::GetBackground(), {}}};

    style.loadJSON(R"STYLE({"name": "Test"})STYLE");
    ASSERT_EQ("Test", style.getName());

    style.loadJSON(R"STYLE({"center": [10, 20]})STYLE");
    ASSERT_EQ("", style.getName());
    ASSERT_EQ((LatLng{20, 10}), *style.getDefaultCamera().center);

    style.loadJSON(R"STYLE({"centerAltitude": 999})STYLE");
    ASSERT_EQ("", style.getName());
    ASSERT_EQ(999, *style.getDefaultCamera().centerAltitude);

    style.loadJSON(R"STYLE({"bearing": 24})STYLE");
    ASSERT_EQ("", style.getName());
    ASSERT_EQ(LatLng{}, *style.getDefaultCamera().center);
    ASSERT_EQ(24, *style.getDefaultCamera().bearing);

    style.loadJSON(R"STYLE({"zoom": 13.3})STYLE");
    ASSERT_EQ("", style.getName());
    ASSERT_EQ(13.3, *style.getDefaultCamera().zoom);

    style.loadJSON(R"STYLE({"pitch": 60})STYLE");
    ASSERT_EQ("", style.getName());
    ASSERT_EQ(60, *style.getDefaultCamera().pitch);

    style.loadJSON(R"STYLE({"roll": 99})STYLE");
    ASSERT_EQ("", style.getName());
    ASSERT_EQ(99, *style.getDefaultCamera().roll);

    style.loadJSON(R"STYLE({})STYLE");
    ASSERT_EQ(Milliseconds(300), *style.getTransitionOptions().duration);
    ASSERT_EQ(std::optional<Duration>{}, style.getTransitionOptions().delay);

    style.loadJSON(R"STYLE({"transition": { "duration": 500, "delay": 50 }})STYLE");
    ASSERT_EQ(Milliseconds(500), *style.getTransitionOptions().duration);
    ASSERT_EQ(Milliseconds(50), *style.getTransitionOptions().delay);

    style.loadJSON(R"STYLE({"name": 23, "center": {}, "bearing": "north", "zoom": null, "pitch": "wide"})STYLE");
    ASSERT_EQ("", style.getName());
    ASSERT_EQ(LatLng{}, *style.getDefaultCamera().center);
    ASSERT_EQ(0, *style.getDefaultCamera().zoom);
    ASSERT_EQ(0, *style.getDefaultCamera().bearing);
    ASSERT_EQ(0, *style.getDefaultCamera().pitch);
}

TEST(Style, Projection) {
    util::RunLoop loop;

    auto fileSource = std::make_shared<StubFileSource>();
    Style::Impl style{fileSource, 1.0, {Scheduler::GetBackground(), {}}};

    style.loadJSON(R"STYLE({"projection": {"type": "globe"}})STYLE");
    ASSERT_EQ(ProjectionDefinition("globe"), style.getProjection()->getType().asConstant());

    style.loadJSON(R"STYLE({})STYLE");
    ASSERT_TRUE(style.getProjection()->getType().isUndefined());

    auto projection = std::make_unique<Projection>();
    projection->setType(ProjectionDefinition("vertical-perspective"));
    style.setProjection(std::move(projection));
    ASSERT_EQ(ProjectionDefinition("vertical-perspective"), style.getProjection()->getType().asConstant());

    // A name that is not a projection keeps the default, with a warning.
    style.loadJSON(R"STYLE({"projection": {"type": "orthographic"}})STYLE");
    ASSERT_TRUE(style.getProjection()->getType().isUndefined());
}

TEST(Style, GlobalState) {
    util::RunLoop loop;

    auto fileSource = std::make_shared<StubFileSource>();
    Style::Impl style{fileSource, 1.0, {Scheduler::GetBackground(), {}}};

    // Defaults from the root "state" property are used as the initial global state.
    style.loadJSON(R"STYLE({
        "version": 8,
        "state": {
            "showLabels": {"default": true},
            "categories": {"default": ["restaurant", "hotel"]},
            "noDefault": {}
        },
        "sources": {},
        "layers": []
    })STYLE");

    auto state = style.getGlobalState();
    ASSERT_EQ(2u, state.size());
    EXPECT_EQ(Value(true), state.at("showLabels"));
    EXPECT_EQ(Value(mapbox::base::ValueArray({Value("restaurant"), Value("hotel")})), state.at("categories"));
    EXPECT_EQ(state.end(), state.find("noDefault"));

    // Setting a property updates the state.
    style.setGlobalStateProperty("showLabels", false);
    EXPECT_EQ(Value(false), style.getGlobalState().at("showLabels"));

    // Properties that are not defined in the style can also be set.
    style.setGlobalStateProperty("custom", 42.0);
    EXPECT_EQ(Value(42.0), style.getGlobalState().at("custom"));

    // A null value resets the property to its default.
    style.setGlobalStateProperty("showLabels", NullValue());
    EXPECT_EQ(Value(true), style.getGlobalState().at("showLabels"));

    // A null value on a property without default resets to null.
    style.setGlobalStateProperty("custom", NullValue());
    EXPECT_EQ(Value(NullValue()), style.getGlobalState().at("custom"));

    // Loading a new style resets the global state.
    style.loadJSON(R"STYLE({"version": 8, "sources": {}, "layers": []})STYLE");
    EXPECT_TRUE(style.getGlobalState().empty());

    // As in GL JS, setting an absent property to null creates an observable
    // null-valued entry even though both forms evaluate to null in expressions.
    const auto beforeNull = style.getGlobalStateShared();
    style.setGlobalStateProperty("neverSet", NullValue());
    EXPECT_NE(beforeNull, style.getGlobalStateShared());
    state = style.getGlobalState();
    ASSERT_EQ(1u, state.size());
    EXPECT_EQ(Value(NullValue()), state.at("neverSet"));

    // Repeating the same null assignment remains a no-op.
    const auto afterNull = style.getGlobalStateShared();
    style.setGlobalStateProperty("neverSet", NullValue());
    EXPECT_EQ(afterNull, style.getGlobalStateShared());
}

TEST(Style, GlobalStateNumericEquality) {
    util::RunLoop loop;

    auto fileSource = std::make_shared<StubFileSource>();
    Style::Impl style{fileSource, 1.0, {Scheduler::GetBackground(), {}}};

    style.loadJSON(R"STYLE({
        "version": 8,
        "state": {"minSpeed": {"default": 50}},
        "sources": {},
        "layers": []
    })STYLE");

    // Setting the same numeric value with a different arithmetic type
    // (integer default vs. runtime double) must be treated as unchanged.
    const auto before = style.getGlobalStateShared();
    style.setGlobalStateProperty("minSpeed", 50.0);
    EXPECT_EQ(before, style.getGlobalStateShared());

    style.setGlobalStateProperty("minSpeed", 51.0);
    EXPECT_NE(before, style.getGlobalStateShared());
}

TEST(Style, GlobalStateVisibility) {
    util::RunLoop loop;
    FixtureLog log;

    auto fileSource = std::make_shared<StubFileSource>();
    Style::Impl style{fileSource, 1.0, {Scheduler::GetBackground(), {}}};

    style.loadJSON(R"STYLE({
        "version": 8,
        "state": {"showBackground": {"default": true}},
        "sources": {},
        "layers": [{
            "id": "background",
            "type": "background",
            "layout": {
                "visibility": ["case", ["to-boolean", ["global-state", "showBackground"]], "visible", "none"]
            }
        }]
    })STYLE");

    Layer* layer = style.getLayer("background");
    ASSERT_TRUE(layer);
    // Parsing the layer happens before it has access to the style's global
    // state, but a valid expression must not emit a spurious warning.
    EXPECT_TRUE(log.empty()) << log.unchecked();
    // The default from the root "state" property applies.
    EXPECT_EQ(VisibilityType::Visible, layer->getVisibility());

    style.setGlobalStateProperty("showBackground", false);
    EXPECT_EQ(VisibilityType::None, layer->getVisibility());

    style.setGlobalStateProperty("showBackground", NullValue());
    EXPECT_EQ(VisibilityType::Visible, layer->getVisibility());

    // Setting a constant visibility replaces the expression: further state
    // changes no longer apply.
    layer->setVisibility(VisibilityType::None);
    style.setGlobalStateProperty("showBackground", true);
    EXPECT_EQ(VisibilityType::None, layer->getVisibility());
}

TEST(Style, VisibilityExpressionSetAtRuntime) {
    util::RunLoop loop;
    FixtureLog log;

    auto fileSource = std::make_shared<StubFileSource>();
    Style::Impl style{fileSource, 1.0, {Scheduler::GetBackground(), {}}};

    style.loadJSON(R"STYLE({
        "version": 8,
        "state": {"showBackground": {"default": false}},
        "sources": {},
        "layers": [{"id": "background", "type": "background"}]
    })STYLE");

    Layer* layer = style.getLayer("background");
    ASSERT_TRUE(layer);
    EXPECT_EQ(VisibilityType::Visible, layer->getVisibility());

    // A visibility expression set after the style has loaded must be
    // evaluated against the current global state right away.
    rapidjson::GenericDocument<rapidjson::UTF8<>, rapidjson::CrtAllocator> document;
    document.Parse<0>(R"(["case", ["to-boolean", ["global-state", "showBackground"]], "visible", "none"])");
    ASSERT_FALSE(document.HasParseError());
    const JSValue* json = &document;
    auto error = layer->setProperty("visibility", conversion::Convertible(json));
    EXPECT_FALSE(error);
    EXPECT_EQ(VisibilityType::None, layer->getVisibility());

    // Runtime global state (not only style defaults) applies as well.
    style.setGlobalStateProperty("showBackground", true);
    ASSERT_TRUE(layer);
    EXPECT_EQ(VisibilityType::Visible, layer->getVisibility());

    document.Parse<0>(R"(["case", ["to-boolean", ["global-state", "showBackground"]], "none", "visible"])");
    ASSERT_FALSE(document.HasParseError());
    error = layer->setProperty("visibility", conversion::Convertible(json));
    EXPECT_FALSE(error);
    EXPECT_EQ(VisibilityType::None, layer->getVisibility());
    EXPECT_TRUE(log.empty()) << log.unchecked();
}

TEST(Style, LayerAddedAfterGlobalStateUpdateUsesCurrentState) {
    util::RunLoop loop;

    auto fileSource = std::make_shared<StubFileSource>();
    Style::Impl style{fileSource, 1.0, {Scheduler::GetBackground(), {}}};
    style.loadJSON(R"STYLE({"version": 8, "sources": {}, "layers": []})STYLE");
    style.setGlobalStateProperty("showLayer", false);

    auto layer = std::make_unique<LineLayer>("line", "source");
    rapidjson::GenericDocument<rapidjson::UTF8<>, rapidjson::CrtAllocator> document;
    document.Parse<0>(R"(["case", ["to-boolean", ["global-state", "showLayer"]], "visible", "none"])");
    ASSERT_FALSE(document.HasParseError());
    const JSValue* json = &document;
    ASSERT_FALSE(layer->setProperty("visibility", conversion::Convertible(json)));
    EXPECT_EQ(VisibilityType::Visible, layer->getVisibility());

    Layer* addedLayer = style.addLayer(std::move(layer));
    ASSERT_NE(addedLayer, nullptr);
    EXPECT_EQ(VisibilityType::None, addedLayer->getVisibility());
}

TEST(Style, VisibilityExpressionRejectsOtherDependencies) {
    util::RunLoop loop;

    auto fileSource = std::make_shared<StubFileSource>();
    Style::Impl style{fileSource, 1.0, {Scheduler::GetBackground(), {}}};

    style.loadJSON(R"STYLE({
        "version": 8,
        "sources": {},
        "layers": [{"id": "background", "type": "background"}]
    })STYLE");

    Layer* layer = style.getLayer("background");
    ASSERT_TRUE(layer);

    // Visibility expressions may only depend on the global state.
    rapidjson::GenericDocument<rapidjson::UTF8<>, rapidjson::CrtAllocator> document;
    document.Parse<0>(R"(["case", [">", ["zoom"], 10], "visible", "none"])");
    ASSERT_FALSE(document.HasParseError());
    const JSValue* json = &document;
    auto error = layer->setProperty("visibility", conversion::Convertible(json));
    EXPECT_TRUE(error);
    EXPECT_EQ(VisibilityType::Visible, layer->getVisibility());
}

TEST(Style, DuplicateSource) {
    util::RunLoop loop;

    auto fileSource = std::make_shared<StubFileSource>();
    Style::Impl style{fileSource, 1.0, {Scheduler::GetBackground(), {}}};

    style.loadJSON(util::read_file("test/fixtures/resources/style-unused-sources.json"));

    style.addSource(std::make_unique<VectorSource>("sourceId", "mptiler://tiles/contours"));

    try {
        style.addSource(std::make_unique<VectorSource>("sourceId", "mptiler://tiles/contours"));
        FAIL() << "Should not have been allowed to add a duplicate source id";
    } catch (const std::runtime_error&) {
        // Expected
    }
}

TEST(Style, RemoveSourceInUse) {
    util::RunLoop loop;

    FixtureLog log;

    auto fileSource = std::make_shared<StubFileSource>();
    Style::Impl style{fileSource, 1.0, {Scheduler::GetBackground(), {}}};

    style.loadJSON(util::read_file("test/fixtures/resources/style-unused-sources.json"));
    style.addSource(std::make_unique<VectorSource>("sourceId", "mptiler://tiles/contours"));
    style.addLayer(std::make_unique<LineLayer>("layerId", "sourceId"));

    // Should not remove the source
    auto removed = style.removeSource("sourceId");
    ASSERT_EQ(nullptr, removed);
    ASSERT_NE(nullptr, style.getSource("sourceId"));

    const FixtureLogObserver::LogMessage logMessage{
        EventSeverity::Warning,
        Event::General,
        int64_t(-1),
        "Source 'sourceId' is in use, cannot remove",
    };

#if defined(WIN32)
    Sleep(1000);
#endif

    EXPECT_EQ(log.count(logMessage), 1u);
}

TEST(Style, LoadJSONCancelsPendingLoadURL) {
    util::RunLoop loop;

    auto fileSource = std::make_shared<::StubFileSource>(
        ResourceOptions::Default(), ClientOptions(), StubFileSource::ResponseType::Manual);
    Style::Impl style{fileSource, 1.0, {Scheduler::GetBackground(), {}}};

    // Start loading a URL (this will be pending)
    auto url = "http://some-url";
    fileSource->styleResponse = [](const Resource&) {
        Response result;
        result.data = std::make_shared<std::string>(util::read_file("test/fixtures/resources/style_vector.json"));
        return result;
    };
    style.loadURL(url);

    // Before the URL request completes, load JSON directly
    const std::string json = R"STYLE({
        "version": 8,
        "name": "Test Style",
        "sources": {},
        "layers": []
    })STYLE";
    style.loadJSON(json);

    // The style should now be loaded with our JSON content
    ASSERT_EQ("Test Style", style.getName());
    ASSERT_EQ("", style.getURL());
    ASSERT_TRUE(style.getJSON().find("Test Style") != std::string::npos);

    fileSource->respondToAll();

    // The style should still show our JSON content, not the URL content
    ASSERT_EQ("Test Style", style.getName());
    ASSERT_NE("Streets", style.getName());
}

TEST(Style, PublicLoadStateDoesNotWaitForResources) {
    util::RunLoop loop;

    auto fileSource = std::make_shared<::StubFileSource>(
        ResourceOptions::Default(), ClientOptions(), StubFileSource::ResponseType::Manual);
    style::Style style{fileSource, 1.0, {Scheduler::GetBackground(), {}}};

    EXPECT_FALSE(style.isLoaded());

    style.loadJSON(R"STYLE({
        "version": 8,
        "sources": {
            "pending": {
                "type": "geojson",
                "data": { "type": "FeatureCollection", "features": [] }
            }
        },
        "layers": []
    })STYLE");
    EXPECT_TRUE(style.isLoaded());

    style.loadURL("http://some-url");
    EXPECT_FALSE(style.isLoaded());
}

TEST(Style, GlobalStatePropertyRequiresLoadedStyle) {
    util::RunLoop loop;

    auto fileSource = std::make_shared<::StubFileSource>(StubFileSource::ResponseType::Synchronous);
    style::Style style{fileSource, 1.0, {Scheduler::GetBackground(), {}}};

    ASSERT_FALSE(style.isLoaded());
    EXPECT_THROW(style.setGlobalStateProperty("showLabels", false), util::MisuseException);
    EXPECT_TRUE(style.getGlobalState().empty());

    style.loadJSON(R"STYLE({
        "version": 8,
        "state": {"showLabels": {"default": true}},
        "sources": {},
        "layers": []
    })STYLE");

    ASSERT_TRUE(style.isLoaded());
    EXPECT_EQ(Value(true), style.getGlobalState().at("showLabels"));
    EXPECT_NO_THROW(style.setGlobalStateProperty("showLabels", false));
    EXPECT_EQ(Value(false), style.getGlobalState().at("showLabels"));
}

TEST(Style, SourceImplsOrder) {
    util::RunLoop loop;
    auto fileSource = std::make_shared<StubFileSource>();
    Style::Impl style{fileSource, 1.0, {Scheduler::GetBackground(), {}}};

    style.addSource(std::make_unique<VectorSource>("c", "mptiler://tiles/contours"));
    style.addSource(std::make_unique<VectorSource>("b", "mptiler://tiles/contours"));
    style.addSource(std::make_unique<VectorSource>("a", "mptiler://tiles/contours"));

    auto sources = style.getSources();
    ASSERT_EQ(3u, sources.size());
    EXPECT_EQ("c", sources[0]->getID());
    EXPECT_EQ("b", sources[1]->getID());
    EXPECT_EQ("a", sources[2]->getID());

    const auto& sourceImpls = *style.getSourceImpls();
    ASSERT_EQ(3u, sourceImpls.size());
    EXPECT_EQ("a", sourceImpls[0]->id);
    EXPECT_EQ("b", sourceImpls[1]->id);
    EXPECT_EQ("c", sourceImpls[2]->id);
}

TEST(Style, AddRemoveImage) {
    util::RunLoop loop;
    auto fileSource = std::make_shared<StubFileSource>();
    Style::Impl style{fileSource, 1.0, {Scheduler::GetBackground(), {}}};
    style.addImage(std::make_unique<style::Image>("one", PremultipliedImage({16, 16}), 2.0f));
    style.addImage(std::make_unique<style::Image>("two", PremultipliedImage({16, 16}), 2.0f));
    style.addImage(std::make_unique<style::Image>("three", PremultipliedImage({16, 16}), 2.0f));

    style.removeImage("one");
    style.removeImage("two");

    EXPECT_TRUE(!!style.getImage("three"));
    EXPECT_FALSE(!!style.getImage("two"));
    EXPECT_FALSE(!!style.getImage("four"));
}

TEST(Style, AddRemoveRemoveImage) {
    // regression test for https://github.com/mapbox/mapbox-gl-native/pull/16391
    util::RunLoop loop;
    auto fileSource = std::make_shared<StubFileSource>();
    Style::Impl style{fileSource, 1.0, {Scheduler::GetBackground(), {}}};
    style.addImage(std::make_unique<style::Image>("one", PremultipliedImage({16, 16}), 2.0f));
    style.addImage(std::make_unique<style::Image>("two", PremultipliedImage({16, 16}), 2.0f));
    style.addImage(std::make_unique<style::Image>("three", PremultipliedImage({16, 16}), 2.0f));

    style.removeImage("one");
    style.removeImage("two");
    style.removeImage("two");

    EXPECT_TRUE(!!style.getImage("three"));
    EXPECT_FALSE(!!style.getImage("two"));
    EXPECT_FALSE(!!style.getImage("four"));
}

TEST(Style, SourceCollectionPublishesUpdates) {
    util::RunLoop loop;
    auto fileSource = std::make_shared<StubFileSource>();
    Style::Impl style{fileSource, 1.0, {Scheduler::GetBackground(), {}}};
    style.loadJSON(R"({"version":8,"sources":{},"layers":[]})");
    style.addLayer(std::make_unique<LineLayer>("line", "late"));

    struct Observer final : style::Observer {
        Style::Impl& style;
        Immutable<std::vector<Immutable<Source::Impl>>> sources;
        explicit Observer(Style::Impl& style_)
            : style(style_),
              sources(style.getSourceImpls()) {}
        void onUpdate() override { sources = style.getSourceImpls(); }
    } observer{style};
    style.setObserver(&observer);

    style.addSource(std::make_unique<GeoJSONSource>("late"));
    EXPECT_EQ(style.getSourceImpls(), observer.sources);

    style.removeLayer("line");
    ASSERT_TRUE(style.removeSource("late"));
    EXPECT_TRUE(observer.sources->empty());
}

TEST(Style, ImageRemovalPublishesUpdates) {
    util::RunLoop loop;
    auto fileSource = std::make_shared<StubFileSource>();
    Style::Impl style{fileSource, 1.0, {Scheduler::GetBackground(), {}}};
    style.loadJSON(R"({"version":8,"sources":{},"layers":[]})");
    style.addImage(std::make_unique<style::Image>("image", PremultipliedImage({1, 1}), 1.0f));

    struct Observer final : style::Observer {
        Style::Impl& style;
        Immutable<std::vector<Immutable<style::Image::Impl>>> images;
        explicit Observer(Style::Impl& style_)
            : style(style_),
              images(style.getImageImpls()) {}
        void onUpdate() override { images = style.getImageImpls(); }
    } observer{style};
    style.setObserver(&observer);
    ASSERT_EQ(1u, observer.images->size());

    style.removeImage("image");
    EXPECT_TRUE(observer.images->empty());
}

TEST(Style, LayerTransitionRefreshesImmutableCollection) {
    util::RunLoop loop;
    auto fileSource = std::make_shared<StubFileSource>();
    Style::Impl style{fileSource, 1.0, {Scheduler::GetBackground(), {}}};
    style.loadJSON(R"({"version":8,"sources":{},"layers":[]})");
    auto layer = std::make_unique<LineLayer>("line", "source");
    auto* line = layer.get();
    style.addLayer(std::move(layer));
    const auto before = style.getLayerImpls();

    line->setLineColorTransition({Milliseconds(123), Milliseconds(45)});
    const auto after = style.getLayerImpls();
    EXPECT_NE(before, after);
    ASSERT_EQ(1u, after->size());
    EXPECT_EQ(line->baseImpl, after->front());
    const auto& impl = static_cast<const LineLayer::Impl&>(*after->front());
    EXPECT_EQ(Milliseconds(123), impl.paint.get<LineColor>().options.duration);
    EXPECT_EQ(Milliseconds(45), impl.paint.get<LineColor>().options.delay);
}

TEST(Style, TransitionOptionsPublishUpdates) {
    util::RunLoop loop;
    auto fileSource = std::make_shared<StubFileSource>();
    Style::Impl style{fileSource, 1.0, {Scheduler::GetBackground(), {}}};
    style.loadJSON(R"({"version":8,"sources":{},"layers":[]})");
    struct Observer final : style::Observer {
        Style::Impl& style;
        TransitionOptions options;
        size_t updates = 0;
        explicit Observer(Style::Impl& style_)
            : style(style_),
              options(style.getTransitionOptions()) {}
        void onUpdate() override {
            options = style.getTransitionOptions();
            ++updates;
        }
    } observer{style};
    style.setObserver(&observer);

    style.setTransitionOptions({Milliseconds(123), Milliseconds(45)});
    EXPECT_EQ(Milliseconds(123), observer.options.duration);
    EXPECT_EQ(Milliseconds(45), observer.options.delay);
    style.setTransitionOptions({Milliseconds(123), Milliseconds(45), false});
    EXPECT_FALSE(observer.options.enablePlacementTransitions);

    const auto updates = observer.updates;
    style.setTransitionOptions({Milliseconds(123), Milliseconds(45), false});
    EXPECT_EQ(updates, observer.updates);
}

namespace {

constexpr const char* runtimeSources[][2] = {
    {"tiles", R"({"type": "vector", "tiles": ["http://example.com/{z}/{x}/{y}.pbf"], "maxzoom": 14})"},
    {"dem",
     R"({"type": "raster-dem", "tiles": ["http://example.com/{z}/{x}/{y}.png"], "encoding": "terrarium",
         "parchment:fine-maxzoom": 16})"},
    {"imagery", R"({"type": "raster", "tiles": ["http://example.com/{z}/{x}/{y}.jpg"], "tileSize": 256})"},
    {"shapes", R"({"type": "geojson", "data": {"type": "FeatureCollection", "features": []}})"},
    {"plan",
     R"({"type": "image", "url": "http://example.com/plan.png",
         "coordinates": [[-1, 1], [1, 1], [1, -1], [-1, -1]]})"},
};

// Every fork property and metadata key on the layer types that take them.
constexpr const char* runtimeLayers[] = {
    R"({"id": "imagery", "type": "raster", "source": "imagery", "paint": {"raster-opacity": 0.8}})",
    R"({"id": "bridges", "type": "line", "source": "tiles", "source-layer": "roads",
        "metadata": {"parchment:horizon-fade": false, "parchment:tile-fade": 300},
        "filter": ["==", ["get", "class"], "bridge"], "minzoom": 12, "maxzoom": 20,
        "layout": {"line-rounded-corner-distance": 2, "line-elevation-profile": ["coalesce", ["get", "profile"], ""]},
        "paint": {"line-pitch-alignment": "viewport", "line-depth-occlusion-factor": 0, "line-occlusion-opacity": 0.5,
                  "line-offset": ["interpolate", ["linear"], ["line-progress"], 0, 0, 1, 4]}})",
    R"({"id": "stations", "type": "symbol", "source": "tiles", "source-layer": "stations",
        "metadata": {"parchment:decal": 1},
        "layout": {"symbol-height-offset": ["get", "height"],
                   "symbol-height-anchor": ["case", ["get", "elevated"], "absolute", "ground"],
                   "symbol-elevation-profile": ["get", "profile"],
                   "symbol-anchor-offset": ["interpolate", ["linear"], ["zoom"], 10, ["literal", [0, 0]], 16,
                                            ["literal", [4, -2]]],
                   "symbol-anchor-offset-alignment": "map", "text-field": ["get", "name"]}})",
    R"({"id": "buildings", "type": "fill-extrusion", "source": "tiles", "source-layer": "buildings",
        "layout": {"fill-extrusion-ground": "center"},
        "paint": {"fill-extrusion-cast-shadows": true,
                  "fill-extrusion-roof-color": ["case", ["boolean", ["feature-state", "hover"], false], "#f00", "#ccc"],
                  "fill-extrusion-roof-color-transition": {"duration": 300},
                  "fill-extrusion-facade-style": ["get", "facade"]}})",
    R"({"id": "markers", "type": "circle", "source": "shapes", "metadata": {"parchment:horizon-fade": false}})",
    R"({"id": "plan", "type": "raster", "source": "plan"})",
};

std::string staticStyle() {
    std::string json = R"({"version": 8, "sources": {)";
    for (const auto& source : runtimeSources) {
        json += std::string(&source == runtimeSources ? "" : ",") + "\"" + source[0] + "\": " + source[1];
    }
    json += R"(}, "layers": [)";
    for (const auto& layer : runtimeLayers) {
        json += std::string(&layer == runtimeLayers ? "" : ",") + layer;
    }
    return json + "]}";
}

constexpr const char* emptyStyle = R"({"version": 8, "sources": {}, "layers": []})";

struct StyleFixture {
    util::RunLoop loop;
    std::shared_ptr<StubFileSource> fileSource = std::make_shared<StubFileSource>();
    Style style{fileSource, 1.0, {Scheduler::GetBackground(), {}}};
};

} // namespace

TEST(Style, AddedFromJSONMatchesTheStyleFile) {
    FixtureLog log;
    StyleFixture loaded;
    loaded.style.loadJSON(staticStyle());

    StyleFixture added;
    added.style.loadJSON(emptyStyle);
    for (const auto& source : runtimeSources) {
        auto result = added.style.addSourceFromJSON(source[0], source[1]);
        ASSERT_TRUE(result) << result.error();
        EXPECT_EQ(added.style.getSource(source[0]), *result);
    }
    for (const auto& layer : runtimeLayers) {
        auto result = added.style.addLayerFromJSON(layer);
        ASSERT_TRUE(result) << result.error();
    }
    EXPECT_EQ(0u, log.uncheckedCount()) << log.unchecked();

    const auto expectedLayers = loaded.style.getLayers();
    const auto actualLayers = added.style.getLayers();
    ASSERT_EQ(expectedLayers.size(), actualLayers.size());
    for (std::size_t i = 0; i < expectedLayers.size(); ++i) {
        EXPECT_EQ(expectedLayers[i]->serialize(), actualLayers[i]->serialize()) << expectedLayers[i]->getID();
        EXPECT_EQ(expectedLayers[i]->getMetadata(), actualLayers[i]->getMetadata()) << expectedLayers[i]->getID();
    }

    const auto& symbol = static_cast<const SymbolLayer&>(*added.style.getLayer("stations"));
    EXPECT_TRUE(symbol.getSymbolAnchorOffset().isExpression() || symbol.getSymbolAnchorOffset().isDataDriven());
    EXPECT_EQ(SymbolAnchorOffsetAlignmentType::Map, symbol.getSymbolAnchorOffsetAlignment().asConstant());
    EXPECT_TRUE(symbol.getMetadata().decal);
    const auto& line = static_cast<const LineLayer&>(*added.style.getLayer("bridges"));
    EXPECT_TRUE(line.getLineElevationProfile().isDataDriven());
    EXPECT_FALSE(line.getMetadata().horizonFade);
    EXPECT_EQ(300, line.getMetadata().tileFadeDuration);

    for (const auto& source : runtimeSources) {
        const Source* expected = loaded.style.getSource(source[0]);
        const Source* actual = added.style.getSource(source[0]);
        ASSERT_TRUE(actual);
        EXPECT_EQ(expected->getType(), actual->getType()) << source[0];
    }
    const auto* dem = added.style.getSource("dem")->as<RasterDEMSource>();
    ASSERT_TRUE(dem);
    const auto& tileset = dem->getURLOrTileset().get<Tileset>();
    EXPECT_EQ(std::optional<uint8_t>(16), tileset.fineMaxZoom);
    EXPECT_EQ(Tileset::RasterEncoding::Terrarium, tileset.rasterEncoding);
    const auto* plan = added.style.getSource("plan")->as<ImageSource>();
    ASSERT_TRUE(plan);
    EXPECT_EQ(std::optional<std::string>("http://example.com/plan.png"), plan->getURL());
}

TEST(Style, AddLayerFromJSONPlacesItBelowALayer) {
    StyleFixture fixture;
    fixture.style.loadJSON(
        R"({"version": 8, "sources": {}, "layers": [{"id": "a", "type": "background"},
            {"id": "b", "type": "background"}]})");

    ASSERT_TRUE(fixture.style.addLayerFromJSON(R"({"id": "c", "type": "background"})", std::string("b")));
    ASSERT_TRUE(fixture.style.addLayerFromJSON(R"({"id": "d", "type": "background"})"));

    std::vector<std::string> ids;
    for (const auto* layer : fixture.style.getLayers()) ids.push_back(layer->getID());
    EXPECT_EQ((std::vector<std::string>{"a", "c", "b", "d"}), ids);
}

TEST(Style, AddLayerFromJSONAddsAnInlineSource) {
    StyleFixture fixture;
    fixture.style.loadJSON(emptyStyle);

    auto layer = fixture.style.addLayerFromJSON(
        R"({"id": "dots", "type": "circle", "source": {"type": "geojson", "data": {"type": "Point", "coordinates": [0, 0]}}})");
    ASSERT_TRUE(layer) << layer.error();
    EXPECT_EQ("dots", (*layer)->getSourceID());
    ASSERT_TRUE(fixture.style.getSource("dots"));
    EXPECT_EQ(SourceType::GeoJSON, fixture.style.getSource("dots")->getType());
}

TEST(Style, AddFromJSONReturnsErrorsAndAddsNothing) {
    StyleFixture fixture;
    fixture.style.loadJSON(
        R"({"version": 8, "sources": {"shapes": {"type": "geojson", "data": {"type": "FeatureCollection", "features": []}},
            "imagery": {"type": "raster", "tiles": ["http://example.com/{z}/{x}/{y}.png"]}},
            "layers": [{"id": "existing", "type": "background"}]})");

    const std::pair<const char*, const char*> badLayers[] = {
        {"{", "Missing a name for object member"},
        {"[]", "layer must be an object"},
        {R"({"type": "fill"})", "layer must have an id"},
        {R"({"id": "x"})", "layer must have a type"},
        {R"({"id": "x", "type": "cloud"})", "Unsupported layer type"},
        {R"({"id": "existing", "type": "background"})", "Layer existing already exists"},
        {R"({"id": "x", "type": "line", "source": "shapes", "paint": {"line-color": 5}})", "line-color"},
        {R"({"id": "x", "type": "line", "source": "shapes", "layout": {"line-elevation-profile": 3}})",
         "line-elevation-profile"},
        {R"({"id": "x", "type": "symbol", "source": "shapes", "layout": {"symbol-anchor-offset-alignment": "sky"}})",
         "symbol-anchor-offset-alignment"},
        {R"({"id": "x", "type": "fill", "source": "shapes", "filter": ["get"]})", "layer 'x': filter: "},
        {R"({"id": "x", "type": "fill", "source": "imagery"})", "is not compatible with source 'imagery'"},
        {R"({"id": "shapes", "type": "fill", "source": {"type": "geojson", "data": {"type": "FeatureCollection", "features": []}}})",
         "Source shapes already exists"},
        {R"({"id": "y", "type": "fill", "source": {"type": "nope"}})", ""},
    };
    for (const auto& [json, message] : badLayers) {
        auto result = fixture.style.addLayerFromJSON(json);
        ASSERT_FALSE(result) << json;
        EXPECT_NE(std::string::npos, result.error().find(message)) << json << ": " << result.error();
    }
    auto below = fixture.style.addLayerFromJSON(R"({"id": "x", "type": "background"})", std::string("missing"));
    ASSERT_FALSE(below);
    EXPECT_NE(std::string::npos, below.error().find("missing"));

    const std::pair<const char*, const char*> badSources[] = {
        {"{", "Missing a name for object member"},
        {R"({"type": "nope"})", "source type"},
        {R"({"type": "image", "url": "http://example.com/a.png"})", "coordinates"},
        {R"({"type": "geojson", "data": {"type": "FeatureCollection", "features": []}})",
         "Source shapes already exists"},
    };
    for (const auto& [json, message] : badSources) {
        auto result = fixture.style.addSourceFromJSON("shapes", json);
        ASSERT_FALSE(result) << json;
        EXPECT_NE(std::string::npos, result.error().find(message)) << json << ": " << result.error();
    }

    EXPECT_EQ(1u, fixture.style.getLayers().size());
    EXPECT_EQ(2u, fixture.style.getSources().size());
}

TEST(Style, SetLayerPropertiesFromJSON) {
    StyleFixture fixture;
    fixture.style.loadJSON(
        R"({"version": 8, "sources": {"shapes": {"type": "geojson", "data": {"type": "FeatureCollection", "features": []}}},
            "layers": [{"id": "route", "type": "line", "source": "shapes", "minzoom": 4,
                        "paint": {"line-color": "red", "line-width": 3}}]})");
    auto& line = static_cast<LineLayer&>(*fixture.style.getLayer("route"));

    EXPECT_FALSE(fixture.style.setLayerPropertiesFromJSON(
        "route",
        R"({"id": "route", "paint": {"line-width": 5, "line-color": null}, "layout": {"line-elevation-profile": ["get", "p"]},
            "metadata": {"parchment:horizon-fade": false}, "minzoom": null, "filter": ["has", "p"]})"));
    EXPECT_EQ(5.f, line.getLineWidth().asConstant());
    EXPECT_TRUE(line.getLineColor().isUndefined());
    EXPECT_TRUE(line.getLineElevationProfile().isDataDriven());
    EXPECT_FALSE(line.getMetadata().horizonFade);
    EXPECT_EQ(-std::numeric_limits<float>::infinity(), line.getMinZoom());
    EXPECT_TRUE(line.getFilter());

    // All or nothing: the valid width is not set when the colour is bad.
    auto error = fixture.style.setLayerPropertiesFromJSON("route", R"({"paint": {"line-width": 9, "line-color": 5}})");
    ASSERT_TRUE(error);
    EXPECT_EQ("layer 'route': line-color: value must be a string", *error);
    EXPECT_EQ(5.f, line.getLineWidth().asConstant());

    EXPECT_TRUE(fixture.style.setLayerPropertiesFromJSON("route", R"({"type": "fill"})"));
    EXPECT_TRUE(fixture.style.setLayerPropertiesFromJSON("route", R"({"source": "other"})"));
    EXPECT_TRUE(fixture.style.setLayerPropertiesFromJSON("missing", R"({})"));
    EXPECT_TRUE(fixture.style.setLayerPropertiesFromJSON("route", R"(nope)"));
}
