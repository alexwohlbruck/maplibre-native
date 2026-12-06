#include <mln/test/util.hpp>

#include <mln/layout/symbol_height.hpp>

using namespace mln;

namespace {
const SymbolElevationFn terrain = [](const Point<float>& p) {
    return p.x;
};
const Point<float> at{100, 0};
} // namespace

TEST(SymbolElevation, OnTheGroundIsTheTerrain) {
    EXPECT_EQ(SymbolElevation(nullptr, {}).get(), nullptr);
    EXPECT_EQ(SymbolElevation(&terrain, {}).get(), &terrain);
}

TEST(SymbolElevation, GroundOffsetIsOverTheTerrain) {
    const SymbolElevation elevation(&terrain, {.offset = 20, .ground = true});
    ASSERT_TRUE(elevation.get());
    EXPECT_EQ((*elevation.get())(at), 120);
}

TEST(SymbolElevation, AbsoluteOffsetIgnoresTheTerrain) {
    const SymbolElevation elevation(&terrain, {.offset = 20, .ground = false});
    ASSERT_TRUE(elevation.get());
    EXPECT_EQ((*elevation.get())(at), 20);
    EXPECT_EQ(SymbolElevation(&terrain, {.offset = 0, .ground = false}).get(), nullptr);
}

TEST(SymbolElevation, OffsetWithoutTerrainIsOverSeaLevel) {
    const SymbolElevation elevation(nullptr, {.offset = 20, .ground = true});
    ASSERT_TRUE(elevation.get());
    EXPECT_EQ((*elevation.get())(at), 20);
}
