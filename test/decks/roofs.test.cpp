#include <mln/test/util.hpp>

#include <mln/decks/deck_geometry.hpp>
#include <mln/decks/roofs.hpp>

using namespace mln::decks;

namespace {

const std::vector<Point> line{mercator(-74, 40.7), mercator(-73.999, 40.7)};

Stand stand(bool roofed, std::optional<std::vector<double>> ground) {
    return {.chain = {.points = line,
                      .layer = 1,
                      .width = 8,
                      .kind = WayKind::Road,
                      .zoom = std::nullopt,
                      .tile = std::nullopt,
                      .road = std::nullopt,
                      .grounded = {true, true},
                      .edges = {5, 3},
                      .sides = std::nullopt,
                      .caps = std::nullopt},
            .surface = {.points = line,
                        .z = {15, 14},
                        .d = {0, 84},
                        .width = 9,
                        .bounds = std::nullopt,
                        .bias = std::nullopt,
                        .low = std::nullopt,
                        .ground = std::move(ground),
                        .lift = std::nullopt,
                        .kind = std::nullopt,
                        .edges = std::nullopt,
                        .tops = std::nullopt,
                        .sidewalks = false,
                        .roofed = roofed}};
}

std::map<std::string, mln::terrain::Footprint> cutsOf(const Stand& s) {
    const Stand* stands[] = {&s};
    return roofCuts(stands);
}

} // namespace

TEST(DeckRoofs, CarvesTheGroundDownToARoofedDecksOwnUnderItsWidth) {
    const auto cuts = cutsOf(stand(true, std::vector<double>{13, 12}));
    ASSERT_EQ(cuts.size(), 1u);
    const auto& cut = cuts.begin()->second;
    EXPECT_FALSE(cut.fill);
    EXPECT_EQ(cut.floor, (std::vector<double>{13, 12}));
    EXPECT_GT(cut.inner[0], 5);
    EXPECT_GT(cut.inner[1], 3);
}

TEST(DeckRoofs, LeavesAnOpenDeckAndOneWithoutItsGroundAlone) {
    EXPECT_TRUE(cutsOf(stand(false, std::vector<double>{13, 12})).empty());
    EXPECT_TRUE(cutsOf(stand(true, std::nullopt)).empty());
}
