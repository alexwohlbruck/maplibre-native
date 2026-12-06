#include <mln/test/util.hpp>

#include <mln/decks/flat_bridges.hpp>

#include <string_view>

using namespace mln::decks;

namespace {

struct StyleLayer {
    std::string_view id, type, sourceLayer;
};

// The web style's own layers (`buildMapStyle` with HD roads), as its test reads them.
constexpr StyleLayer layers[] = {
    {"Bridge", "fill", "transportation"},
    {"Bridge area outline", "line", "transportation"},
    {"Major road bridge", "line", "transportation"},
    {"Road surface bridge", "fill", "road_surfaces"},
    {"Road glyph bridge", "symbol", "road_glyphs"},
    {"Major road", "line", "transportation"},
    {"Highway", "line", "transportation"},
    {"Road surface", "fill", "road_surfaces"},
    {"Road glyph", "symbol", "road_glyphs"},
    {"Road labels", "symbol", "transportation_name"},
    {"Oneway", "symbol", "transportation"},
    {"Highway shield", "symbol", "transportation_name"},
};

const StyleLayer& layer(std::string_view id) {
    for (const auto& l : layers) {
        if (l.id == id) return l;
    }
    throw std::runtime_error("no layer");
}

bool flat(std::string_view id) {
    const auto& l = layer(id);
    return isFlatBridge(l.id, l.type, l.sourceLayer);
}

bool label(std::string_view id) {
    const auto& l = layer(id);
    return isFlatBridgeLabel(l.type, l.sourceLayer);
}

} // namespace

TEST(FlatBridges, HoldsEveryFlatCopyOfABridgeItsAreaIncluded) {
    for (const auto id :
         {"Bridge", "Bridge area outline", "Major road bridge", "Road surface bridge", "Road glyph bridge"}) {
        EXPECT_TRUE(flat(id)) << id;
    }
}

TEST(FlatBridges, LeavesWhatRunsUnderABridgeAlone) {
    for (const auto id : {"Major road", "Highway", "Road surface", "Road glyph"}) {
        EXPECT_FALSE(flat(id)) << id;
    }
}

TEST(FlatBridges, LabelsHoldRoadNamesAndArrowsAndOnlyThose) {
    for (const auto id : {"Road labels", "Oneway", "Highway shield"}) {
        EXPECT_TRUE(label(id)) << id;
    }
    EXPECT_FALSE(label("Road glyph"));
}
