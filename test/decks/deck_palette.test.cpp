#include <mln/test/util.hpp>

#include <mln/decks/deck_palette.hpp>
#include <mln/style/parser.hpp>

using namespace mln;
using namespace mln::decks;

TEST(DeckPalette, HslReadsABasemapTokenAsRgb) {
    EXPECT_EQ(hsl("hsl(0, 0%, 100%)"), (std::array<float, 3>{1, 1, 1}));
    const auto green = hsl("hsl(120, 100%, 25%)");
    EXPECT_NEAR(green[0], 0, 1e-6);
    EXPECT_NEAR(green[1], 0.5, 1e-6);
    EXPECT_NEAR(green[2], 0, 1e-6);
}

TEST(DeckPalette, ReadsTheStyleMetadataOverTheLightPalette) {
    style::Parser parser;
    const std::string style =
        R"json({"version": 8, "sources": {}, "layers": [], "metadata": {"parchment:deck-palette": {)json"
        R"json("surface": [0.1, 0.2, 0.3], "concrete": "hsl(0, 0%, 50%)", "nonsense": [1, 1, 1]}}})json";
    ASSERT_FALSE(parser.parse(style));
    ASSERT_TRUE(parser.deckPalette);
    auto palette = *parser.deckPalette;
    EXPECT_EQ(*palette.find("surface"), (std::array<float, 3>{0.1f, 0.2f, 0.3f}));
    EXPECT_EQ(*palette.find("concrete"), (std::array<float, 3>{0.5f, 0.5f, 0.5f}));
    EXPECT_EQ(*palette.find("rail"), *DeckPalette::light().find("rail"));
}

TEST(DeckPalette, AStyleWithoutOneHasNone) {
    style::Parser parser;
    const std::string style = R"({"version": 8, "sources": {}, "layers": [], "metadata": {"other": 1}})";
    ASSERT_FALSE(parser.parse(style));
    EXPECT_FALSE(parser.deckPalette);
}
