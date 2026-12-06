#include <mln/test/util.hpp>

#include <mln/text/placement.hpp>
#include <mln/text/symbol_clip.hpp>
#include <mln/util/constants.hpp>

using namespace mln;

namespace {

LinearRing<double> ring(std::initializer_list<Point<double>> points) {
    return LinearRing<double>(points);
}

// The north-west quarter of tile 1/1/0, with a hole in its middle
const Polygon<double> area{
    ring({{0, 85.0511}, {90, 85.0511}, {90, 66.5133}, {0, 66.5133}, {0, 85.0511}}),
    ring({{40, 80}, {50, 80}, {50, 78}, {40, 78}, {40, 80}}),
};
const CanonicalTileID tile{1, 1, 0};

std::vector<Point<double>> at(std::initializer_list<Point<double>> fractions) {
    std::vector<Point<double>> points;
    for (const auto& p : fractions) points.emplace_back(util::EXTENT * p.x, util::EXTENT * p.y);
    return points;
}

} // namespace

TEST(SymbolClip, HoldsThePointsInsideTheAreaAndNoneOutsideIt) {
    const auto clipped = SymbolClip({"names"}, area).tester({"names"}, tile);
    ASSERT_TRUE(clipped);
    EXPECT_TRUE(clipped(at({{0.125, 0.125}})));
    EXPECT_FALSE(clipped(at({{0.75, 0.125}})));
    EXPECT_FALSE(clipped(at({{0.125, 0.75}})));
}

TEST(SymbolClip, LeavesAHoleUnclipped) {
    const auto clipped = SymbolClip({"names"}, area).tester({"names"}, tile);
    EXPECT_FALSE(clipped(at({{0.25, 0.255}})));
}

TEST(SymbolClip, HoldsALineOnlyWhereAllOfItLiesInOnePolygon) {
    const auto clipped = SymbolClip({"names"}, area).tester({"names"}, tile);
    EXPECT_TRUE(clipped(at({{0.05, 0.05}, {0.1, 0.1}, {0.15, 0.05}})));
    EXPECT_FALSE(clipped(at({{0.05, 0.05}, {0.75, 0.05}}))); // one end outside
    EXPECT_FALSE(clipped(at({{0.2, 0.255}, {0.3, 0.255}}))); // across the hole
}

TEST(SymbolClip, DoesNotHoldALineRunningIntoTheNextPolygon) {
    const MultiPolygon<double> halves{
        {ring({{0, 85.0511}, {45, 85.0511}, {45, 66.5133}, {0, 66.5133}, {0, 85.0511}})},
        {ring({{45, 85.0511}, {90, 85.0511}, {90, 66.5133}, {45, 66.5133}, {45, 85.0511}})},
    };
    const auto clipped = SymbolClip({"names"}, halves).tester({"names"}, tile);
    EXPECT_TRUE(clipped(at({{0.1, 0.1}, {0.2, 0.1}})));
    EXPECT_FALSE(clipped(at({{0.2, 0.1}, {0.3, 0.1}})));
}

TEST(SymbolClip, NamingOneLayerOfASharedBucketClipsIt) {
    EXPECT_TRUE(SymbolClip({"names"}, area).tester({"labels", "names"}, tile));
}

TEST(SymbolClip, NoTesterForALayerItDoesNotNameOrATileItDoesNotReach) {
    const SymbolClip clip({"names"}, area);
    EXPECT_FALSE(clip.tester({"places"}, tile));
    EXPECT_FALSE(clip.tester({"names"}, {1, 0, 1}));
}

TEST(SymbolClip, ClipsNothingForOtherGeometry) {
    EXPECT_TRUE(SymbolClip({"names"}, LineString<double>{{0, 80}, {10, 80}}).getPolygons().empty());
}

namespace {
const std::string sourceLayer;
const std::string bucket;
RefIndexedSubfeature key(uint16_t group) {
    return {0, sourceLayer, bucket, 0, 0, group};
}
} // namespace

TEST(CollisionGroups, OneUnfilteredGroupByDefault) {
    CollisionGroups groups(true);
    const auto& group = groups.get("a", "x");
    EXPECT_EQ(group.first, 0);
    EXPECT_FALSE(group.second);
}

TEST(CollisionGroups, IsolatesALayerFromEveryOtherLayer) {
    CollisionGroups groups(true, std::make_shared<std::set<std::string>>(std::set<std::string>{"dots"}));
    const auto dots = groups.get("a", "dots");
    const auto labels = groups.get("a", "labels");
    EXPECT_NE(dots.first, 0);
    EXPECT_TRUE((*dots.second)(key(dots.first)));
    EXPECT_FALSE((*dots.second)(key(0)));
    EXPECT_EQ(labels.first, 0);
    EXPECT_TRUE((*labels.second)(key(0)));
    EXPECT_FALSE((*labels.second)(key(dots.first)));
}

TEST(CollisionGroups, EachIsolatedLayerIsAGroupOfItsOwn) {
    CollisionGroups groups(true, std::make_shared<std::set<std::string>>(std::set<std::string>{"dots", "pins"}));
    const auto dots = groups.get("a", "dots").first;
    EXPECT_NE(dots, groups.get("a", "pins").first);
    EXPECT_EQ(dots, groups.get("b", "dots").first);
}

TEST(CollisionGroups, KeepsPerSourceGroupsWhenCrossSourceCollisionsAreOff) {
    CollisionGroups groups(false, std::make_shared<std::set<std::string>>(std::set<std::string>{"dots"}));
    EXPECT_EQ(groups.get("a", "x").first, groups.get("a", "y").first);
    EXPECT_NE(groups.get("a", "x").first, groups.get("b", "x").first);
    EXPECT_NE(groups.get("a", "dots").first, groups.get("a", "x").first);
}
