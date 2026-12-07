#include <mln/test/util.hpp>

#include <mln/tunnels/tunnel_build.hpp>

#include <cmath>

using namespace mln::tunnels;
using mln::PropertyMap;
using mln::Value;
namespace terrain = mln::terrain;

namespace {

constexpr double M = 1 / 30400000.0;
constexpr double originY = 0.3761;
constexpr double originX = 0.2944;

Point at(double east, double north = 0) {
    return {originX + east * M, originY - north * M};
}

/// A cut opening 9 m east of a portal at `east`, its bore running 12 m west, 3 m under ground at 10 m
ServedCut cutAt(const std::string& key, double north, std::optional<std::string> shared = std::nullopt) {
    std::vector<Point> points;
    for (double e = 9; e >= -12; e -= 3) points.push_back(at(e, north));
    const std::size_t portal = 3;
    std::vector<double> floor, wall;
    for (std::size_t i = 0; i < points.size(); i++) {
        floor.push_back(i >= portal ? 7 : 10 - static_cast<double>(i));
        wall.push_back(i > portal ? 12.4 : 10);
    }
    return {.key = key,
            .points = points,
            .at = portal,
            .edges = {3, 3},
            .cut = {.floor = floor, .walls = {wall, wall}, .open = 0, .crown = 12.5, .headroom = 4.6, .base = 7},
            .kind = BoreKind::Road,
            .face = std::nullopt,
            .piers = {},
            .cover = std::nullopt,
            .under = false,
            .shared = std::move(shared)};
}

const TunnelColors colors{.surface = {0.5, 0.5, 0.5}, .concrete = {0.9, 0.9, 0.9}, .parapet = {1, 1, 1}};

} // namespace

TEST(TunnelBuild, CarvesTheCutDownToItsFloorAndFillsOverTheBore) {
    const auto cut = cutAt("a", 0);
    const auto footprints = carvingFor(cut);
    ASSERT_EQ(2u, footprints.size());
    const auto& floor = footprints[0];
    EXPECT_FALSE(floor.fill);
    // From where the cut opens to just past the portal, the sill 3 m inside it
    EXPECT_EQ(cut.at - cut.cut.open + 2, floor.points.size());
    EXPECT_NEAR(-3, (floor.points.back()[0] - originX) / M, 0.05);
    EXPECT_EQ(cut.cut.floor[cut.at], floor.floor.back());
    const auto& over = footprints[1];
    EXPECT_TRUE(over.fill);
    // Up to the headwall's top until 4.5 m behind its face, then banking down
    EXPECT_DOUBLE_EQ(cut.cut.crown, over.floor.front());
    EXPECT_LT(over.floor.back(), cut.cut.crown);
}

TEST(TunnelBuild, BuildsEachCutsMeshesAboutTheOriginExaggerated) {
    const auto cut = cutAt("a", 0);
    const auto flat = buildTunnels({cut}, at(0), 1, colors);
    const auto tall = buildTunnels({cut}, at(0), 2, colors);
    ASSERT_GT(flat.mesh.walls.vertexCount(), 0u);
    ASSERT_GT(flat.mesh.mouth.vertexCount(), 0u);
    ASSERT_GT(flat.mesh.lid.vertexCount(), 0u);
    ASSERT_GT(flat.mesh.bore.vertexCount(), 0u);
    ASSERT_EQ(1u, flat.floors.size());
    EXPECT_EQ(0u, flat.floors[0].from);
    EXPECT_EQ(flat.mesh.floor.vertexCount(), flat.floors[0].to);
    EXPECT_EQ((std::array<Point, 2>{cut.points[0], cut.points[cut.at]}), flat.floors[0].ends);
    double top = 0, tallTop = 0;
    for (std::size_t i = 2; i < flat.mesh.walls.position.size(); i += 3) {
        top = std::max(top, flat.mesh.walls.position[i]);
        tallTop = std::max(tallTop, tall.mesh.walls.position[i]);
        EXPECT_LT(std::abs(flat.mesh.walls.position[i - 2]), 30 * M) << "relative to the origin";
    }
    // The crown, 12.5 m, and the coping over it, drawn twice as high
    EXPECT_NEAR((2 * 12.5 + 0.15) / (12.5 + 0.15), tallTop / top, 1e-9);
    // The carving is the ground's, unexaggerated
    ASSERT_EQ(flat.footprints.size(), tall.footprints.size());
    EXPECT_EQ("a|0", flat.footprints[0].first);
    EXPECT_EQ(flat.footprints[0].second.floor, tall.footprints[0].second.floor);
}

TEST(TunnelBuild, JoinsTheHeadwallsOfPortalsSideBySide) {
    const auto alone = buildTunnels({cutAt("a", 0, "pair"), cutAt("b", 12)}, at(0), 1, colors);
    const auto joined = buildTunnels({cutAt("a", 0, "pair"), cutAt("b", 12, "pair")}, at(0), 1, colors);
    EXPECT_GT(joined.mesh.walls.vertexCount(), alone.mesh.walls.vertexCount());
    ASSERT_EQ(5u, joined.footprints.size());
    EXPECT_EQ("pair|join0", joined.footprints.back().first);
    EXPECT_TRUE(joined.footprints.back().second.fill);
}

TEST(TunnelBuild, ShowsTheFloorsWhoseEndsAreNotBothOnCarvedTiles) {
    const std::vector<FloorRange> floors{{.from = 0, .to = 6, .ends = {at(9), at(0)}},
                                         {.from = 6, .to = 12, .ends = {at(9, 200), at(0, 200)}}};
    const terrain::Bounds aroundFirst{originX - 20 * M, originY - 20 * M, originX + 20 * M, originY + 20 * M};
    const auto exposed = exposedFloors(floors, {aroundFirst});
    ASSERT_EQ(1u, exposed.size());
    EXPECT_EQ(6u, exposed[0].from);
    EXPECT_EQ(2u, exposedFloors(floors, {}).size());
}

TEST(TunnelBuild, FillsTheRoadBedsBeforeCarvingTheCuts) {
    const terrain::ServedBed bed{.key = "bed", .points = {at(-20), at(20)}, .floor = {12, 12}, .half = 4};
    const auto onlyBeds = buildTunnels({}, at(0), 1, colors, {bed});
    ASSERT_EQ(1u, onlyBeds.footprints.size());
    EXPECT_EQ("bed", onlyBeds.footprints[0].first);
    EXPECT_TRUE(onlyBeds.footprints[0].second.fill);
    EXPECT_EQ(0u, onlyBeds.mesh.walls.vertexCount());

    const auto both = buildTunnels({cutAt("a", 0)}, at(0), 1, colors, {bed});
    ASSERT_EQ(3u, both.footprints.size());
    EXPECT_EQ("bed", both.footprints[0].first) << "filled first, so a cut opening off it is carved into it";
}
