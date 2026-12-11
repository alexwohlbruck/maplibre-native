#include <mln/test/util.hpp>
#include <mln/test/fixture_log_observer.hpp>

#include <mln/style/expression/dsl.hpp>
#include <mln/style/parser.hpp>
#include <mln/style/layers/fill_extrusion_layer.hpp>
#include <mln/style/layers/line_layer.hpp>
#include <mln/style/layers/symbol_layer.hpp>
#include <mln/util/io.hpp>
#include <mln/util/enum.hpp>
#include <mln/util/string.hpp>
#include <mln/util/tileset.hpp>

#include <rapidjson/document.h>

#include <iostream>
#include <fstream>
#include <set>

#if defined(WIN32)
#include <windows.h>
#ifdef GetObject
#undef GetObject
#endif
#else
#include <dirent.h>
#endif

using namespace mln;

using Message = std::pair<uint32_t, std::string>;
using Messages = std::vector<Message>;

class StyleParserTest : public ::testing::TestWithParam<std::string> {};

TEST_P(StyleParserTest, ParseStyle) {
    const std::string base = std::string("test/fixtures/style_parser/") + GetParam();

    using namespace std::string_literals;
    SCOPED_TRACE("Loading: "s + base);

    FixtureLog log;

    rapidjson::GenericDocument<rapidjson::UTF8<>, rapidjson::CrtAllocator> infoDoc;
    infoDoc.Parse<0>(util::read_file(base + ".info.json").c_str());
    ASSERT_FALSE(infoDoc.HasParseError());
    ASSERT_TRUE(infoDoc.IsObject());

    style::Parser parser;
    if (auto error = parser.parse(util::read_file(base + ".style.json"))) {
        Log::Error(Event::ParseStyle, "Failed to parse style: " + util::toString(error));
    }

    ASSERT_TRUE(infoDoc.IsObject());
    for (const auto& property : infoDoc.GetObject()) {
        const std::string name{property.name.GetString(), property.name.GetStringLength()};
        const JSValue& value = property.value;
        ASSERT_EQ(true, value.IsObject());

        if (value.HasMember("log")) {
            const JSValue& js_log = value["log"];
            ASSERT_EQ(true, js_log.IsArray());
            for (auto& js_entry : js_log.GetArray()) {
                ASSERT_EQ(true, js_entry.IsArray());
                ASSERT_GE(4u, js_entry.Size());

                const uint32_t count = js_entry[rapidjson::SizeType(0)].GetUint();
                const FixtureLogObserver::LogMessage message{
                    *Enum<EventSeverity>::toEnum(js_entry[rapidjson::SizeType(1)].GetString()),
                    *Enum<Event>::toEnum(js_entry[rapidjson::SizeType(2)].GetString()),
                    int64_t(-1),
                    js_entry[rapidjson::SizeType(3)].GetString()};

#if defined(WIN32)
                Sleep(10);
#endif

                SCOPED_TRACE("Checking: "s + message.msg);

                const auto observedCount = log.count(message);
                EXPECT_EQ(count, observedCount) << "Message: " << message << std::endl;
            }
        }

        const auto& unchecked = log.unchecked();
        if (unchecked.size()) {
            std::cerr << "Unchecked Log Messages (" << base << "/" << name << "): " << std::endl << unchecked;
        }

        ASSERT_EQ(0u, unchecked.size());
    }
}

static void populateNames(std::vector<std::string>& names) {
    const std::string ending = ".info.json";

    std::string style_directory = "test/fixtures/style_parser";

    auto testName = [&](const std::string& name) {
        if (name.length() >= ending.length() && name.ends_with(ending)) {
            names.push_back(name.substr(0, name.length() - ending.length()));
        }
    };

#if defined(WIN32)
    style_directory += "/*";
    WIN32_FIND_DATAA ffd;
    HANDLE hFind = FindFirstFileA(style_directory.c_str(), &ffd);
    if (hFind != INVALID_HANDLE_VALUE) {
        do {
            const std::string name = ffd.cFileName;
            testName(name);
        } while (FindNextFileA(hFind, &ffd) != 0);
        FindClose(hFind);
    }
#else
    DIR* dir = opendir(style_directory.c_str());
    if (dir != nullptr) {
        for (dirent* dp = nullptr; (dp = readdir(dir)) != nullptr;) {
            const std::string name = dp->d_name;
            testName(name);
        }
        closedir(dir);
    }
#endif
}

INSTANTIATE_TEST_SUITE_P(StyleParser, StyleParserTest, ::testing::ValuesIn([] {
                             std::vector<std::string> names;
                             populateNames(names);
                             EXPECT_GT(names.size(), 0u);
                             return names;
                         }()));

TEST(StyleParser, SpriteAsString) {
    style::Parser parser;
    parser.parse(R"({
        "version": 8,
        "sprite": "https://example.com/default/markers"
    })");
    auto result = &parser.sprites;
    ASSERT_EQ(1, result->size());
    ASSERT_EQ("https://example.com/default/markers", result->at(0).spriteURL);
    ASSERT_EQ("default", result->at(0).id);
}

TEST(StyleParser, SpriteAsArrayEmpty) {
    style::Parser parser;
    parser.parse(R"({
        "version": 8,
        "sprite": []
    })");
    auto result = &parser.sprites;
    ASSERT_EQ(0, result->size());
}

TEST(StyleParser, SpriteAsArraySingle) {
    style::Parser parser;
    parser.parse(R"({
        "version": 8,
        "sprite": [{
            "id": "default",
            "url": "https://example.com/default/markers"
        }]
    })");
    auto result = &parser.sprites;
    ASSERT_EQ(1, result->size());
    ASSERT_EQ("https://example.com/default/markers", result->at(0).spriteURL);
    ASSERT_EQ("default", result->at(0).id);
}

TEST(StyleParser, SpriteAsArrayMultiple) {
    style::Parser parser;
    parser.parse(R"({
        "version": 8,
        "sprite": [{
            "id": "default",
            "url": "https://example.com/default/markers"
        },{
            "id": "hiking",
            "url": "https://example.com/hiking/markers"
        }]
    })");
    auto result = &parser.sprites;
    ASSERT_EQ(2, result->size());
    ASSERT_EQ("https://example.com/default/markers", result->at(0).spriteURL);
    ASSERT_EQ("default", result->at(0).id);
    ASSERT_EQ("https://example.com/hiking/markers", result->at(1).spriteURL);
    ASSERT_EQ("hiking", result->at(1).id);
}

TEST(StyleParser, FontStacks) {
    style::Parser parser;
    parser.parse(util::read_file("test/fixtures/style_parser/font_stacks.json"));
    std::set<mln::FontStack> expected = {
        {"a"},
        {"a", "b"},
        {"a", "b", "c"},
    };
    std::set<mln::FontStack> result = parser.fontStacks();
    ASSERT_EQ(expected, result);
}

TEST(StyleParser, FontStacksNoTextField) {
    style::Parser parser;
    parser.parse(R"({
        "version": 8,
        "layers": [{
            "id": "symbol",
            "type": "symbol",
            "source": "vector",
            "layout": {
                "text-font": ["a"]
            }
        }]
    })");
    auto result = parser.fontStacks();
    ASSERT_EQ(0u, result.size());
}

TEST(StyleParser, FontStacksCaseExpression) {
    style::Parser parser;
    parser.parse(R"({
        "version": 8,
        "layers": [{
            "id": "symbol",
            "type": "symbol",
            "source": "vector",
            "layout": {
                "text-field": "a",
                "text-font": ["case", ["==", "a", ["string", ["get", "text-font"]]], ["literal", ["Arial"]], ["literal", ["Helvetica"]]]
            }
        }]
    })");
    std::set<mln::FontStack> expected;
    expected.insert(FontStack({"Arial"}));
    expected.insert(FontStack({"Helvetica"}));
    std::set<mln::FontStack> result = parser.fontStacks();
    ASSERT_EQ(expected, result);
}

TEST(StyleParser, FontStacksMatchExpression) {
    style::Parser parser;
    parser.parse(R"({
        "version": 8,
        "layers": [{
            "id": "symbol",
            "type": "symbol",
            "source": "vector",
            "layout": {
                "text-field": "a",
                "text-font": ["match", ["get", "text-font"], "a", ["literal", ["Arial"]], ["literal", ["Helvetica"]]]
            }
        }]
    })");
    std::set<mln::FontStack> expected;
    expected.insert(FontStack({"Arial"}));
    expected.insert(FontStack({"Helvetica"}));
    std::set<mln::FontStack> result = parser.fontStacks();
    ASSERT_EQ(expected, result);
}

TEST(StyleParser, FontStacksStepExpression) {
    style::Parser parser;
    parser.parse(R"({
        "version": 8,
        "layers": [{
            "id": "symbol",
            "type": "symbol",
            "source": "vector",
            "layout": {
                "text-field": "a",
                "text-font": ["array", "string", ["step", ["get", "text-font"], ["literal", ["Arial"]], 0, ["literal", ["Helvetica"]]]]
            }
        }]
    })");
    std::set<mln::FontStack> expected;
    expected.insert(FontStack({"Arial"}));
    expected.insert(FontStack({"Helvetica"}));
    std::set<mln::FontStack> result = parser.fontStacks();
    ASSERT_EQ(expected, result);
}

TEST(StyleParser, FontStacksGetExpression) {
    // Invalid style, but not currently validated.
    style::Parser parser;
    parser.parse(R"({
        "version": 8,
        "layers": [{
            "id": "symbol",
            "type": "symbol",
            "source": "vector",
            "layout": {
                "text-field": "a",
                "text-font": ["array", "string", ["get", "text-font"]]
            }
        }]
    })");
    auto result = parser.fontStacks();
    ASSERT_EQ(0u, result.size());
}

TEST(StyleParser, ZoomCurve) {
    using namespace mln::style;
    using namespace mln::style::expression;
    using namespace mln::style::expression::dsl;

    const auto zoomInterp = []() {
        return interpolate(linear(), zoom(), 0.0, literal(0.0), 0.0, literal(0.0));
    };

    auto expr1 = interpolate(linear(), literal(0.0), 0.0, zoomInterp(), 0.0, zoomInterp());
    ASSERT_TRUE(expr1);
    ASSERT_TRUE(findZoomCurveChecked(*expr1).is<std::nullptr_t>());

    auto expr2 = interpolate(linear(), zoom(), 0.0, literal(0.0), 0.0, zoomInterp());
    ASSERT_TRUE(expr2);
    ASSERT_TRUE(findZoomCurveChecked(*expr2).is<std::nullptr_t>());
}

TEST(StyleParser, ParchmentForkProperties) {
    using namespace mln::style;
    FixtureLog log;

    Parser parser;
    auto error = parser.parse(R"JSON({
        "version": 8,
        "projection": {"type": ["interpolate", ["linear"], ["zoom"], 10, "vertical-perspective", 12, "mercator"]},
        "sky": {"sky-color": "#199EF3", "fog-color": "#ffffff", "atmosphere-blend": ["interpolate", ["linear"], ["zoom"], 0, 1, 12, 0]},
        "terrain": {"source": "dem", "exaggeration": 1, "shading": 1.5},
        "sources": {
            "dem": {"type": "raster-dem", "tiles": ["http://example.com/{z}/{x}/{y}.png"]},
            "tiles": {"type": "vector", "tiles": ["http://example.com/{z}/{x}/{y}.pbf"]}
        },
        "layers": [{
            "id": "bridges", "type": "line", "source": "tiles", "source-layer": "roads",
            "layout": {
                "line-rounded-corner-distance": 2,
                "line-elevation-profile": ["coalesce", ["get", "profile"], ""]
            },
            "paint": {"line-pitch-alignment": "viewport", "line-depth-occlusion-factor": 0, "line-occlusion-opacity": 0.5}
        }, {
            "id": "stations", "type": "symbol", "source": "tiles", "source-layer": "stations",
            "layout": {
                "symbol-height-offset": ["get", "height"],
                "symbol-height-anchor": ["case", ["get", "elevated"], "absolute", "ground"],
                "symbol-elevation-profile": ["get", "profile"],
                "symbol-anchor-offset": ["interpolate", ["linear"], ["zoom"], 10, ["literal", [0, 0]], 16, ["literal", [4, -2]]],
                "symbol-anchor-offset-alignment": "map"
            }
        }, {
            "id": "buildings", "type": "fill-extrusion", "source": "tiles", "source-layer": "buildings",
            "layout": {"fill-extrusion-ground": "center"},
            "paint": {
                "fill-extrusion-cast-shadows": true,
                "fill-extrusion-roof-color": ["case", ["boolean", ["feature-state", "hover"], false], "#f00", "#ccc"],
                "fill-extrusion-roof-color-transition": {"duration": 300},
                "fill-extrusion-facade-style": ["get", "facade"],
                "fill-extrusion-facade-seed": ["%", ["to-number", ["id"]], 65536]
            }
        }]
    })JSON");

    ASSERT_FALSE(error) << util::toString(error);
    EXPECT_EQ(0u, log.uncheckedCount()) << log.unchecked();
    ASSERT_EQ(3u, parser.layers.size());

    ASSERT_TRUE(parser.terrain);
    EXPECT_EQ("dem", parser.terrain->getSource());
    EXPECT_EQ(1.5f, parser.terrain->getShading());

    const auto& line = static_cast<const LineLayer&>(*parser.layers[0]);
    EXPECT_EQ(2.f, line.getLineRoundedCornerDistance().asConstant());
    EXPECT_TRUE(line.getLineElevationProfile().isDataDriven());
    EXPECT_EQ(AlignmentType::Viewport, line.getLinePitchAlignment().asConstant());
    EXPECT_EQ(0.f, line.getLineDepthOcclusionFactor().asConstant());

    const auto& symbol = static_cast<const SymbolLayer&>(*parser.layers[1]);
    EXPECT_TRUE(symbol.getSymbolHeightOffset().isDataDriven());
    EXPECT_TRUE(symbol.getSymbolHeightAnchor().isDataDriven());
    EXPECT_TRUE(symbol.getSymbolElevationProfile().isDataDriven());
    EXPECT_TRUE(symbol.getSymbolAnchorOffset().isExpression());
    EXPECT_EQ(SymbolAnchorOffsetAlignmentType::Map, symbol.getSymbolAnchorOffsetAlignment().asConstant());

    const auto& extrusion = static_cast<const FillExtrusionLayer&>(*parser.layers[2]);
    EXPECT_EQ(FillExtrusionGroundType::Center, extrusion.getFillExtrusionGround().asConstant());
    EXPECT_TRUE(extrusion.getFillExtrusionCastShadows().asConstant());
    EXPECT_TRUE(extrusion.getFillExtrusionRoofColor().isDataDriven());
    EXPECT_EQ(std::chrono::milliseconds(300), *extrusion.getFillExtrusionRoofColorTransition().duration);
    EXPECT_TRUE(extrusion.getFillExtrusionFacadeStyle().isDataDriven());
    EXPECT_TRUE(extrusion.getFillExtrusionFacadeSeed().isDataDriven());
}

TEST(StyleParser, Sky) {
    style::Parser parser;
    parser.parse(R"JSON({"version": 8, "sources": {}, "layers": [], "sky": {
        "sky-color": "#0000ff",
        "fog-color": "rgba(255, 0, 0, 0.5)",
        "sky-horizon-blend": ["interpolate", ["linear"], ["zoom"], 10, 0.2, 16, 0.8]
    }})JSON");
    ASSERT_TRUE(parser.sky);
    const auto sky = parser.sky->evaluate(13);
    EXPECT_EQ(Color::blue(), sky.skyColor);
    EXPECT_EQ(Color::white(), sky.horizonColor) << "the spec's default";
    EXPECT_EQ(*Color::parse("rgba(255, 0, 0, 0.5)"), sky.fogColor);
    EXPECT_FLOAT_EQ(0.5f, sky.skyHorizonBlend);

    style::Parser none;
    none.parse(R"({"version": 8, "sources": {}, "layers": []})");
    EXPECT_FALSE(none.sky);
}
