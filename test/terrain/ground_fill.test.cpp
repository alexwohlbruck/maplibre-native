#include <mln/test/float_elevation.hpp>
#include <mln/test/util.hpp>

#include <mln/terrain/ground_fill.hpp>

#include <cmath>

using namespace mln::terrain;
using mln::CanonicalTileID;
using mln::test::FloatElevation;

namespace {

// About a metre in mercator units at New York's latitude, from the middle of a z17 tile
constexpr double M = 1 / 30400000.0;
constexpr uint8_t z = 17;
constexpr uint32_t tx = 38590;
constexpr uint32_t ty = 49300;
const double n = std::exp2(z);
const double originX = (tx + 0.5) / n;
const double originY = (ty + 0.5) / n;

Point at(double east, double south) {
    return {originX + east * M, originY + south * M};
}

std::array<double, 2> metresOf(const Point& p) {
    return {(p[0] - originX) / M, (p[1] - originY) / M};
}

// A model covering 20 m square round its origin, a slab as a podium would be: the web's planCoverage of it covers
// every 1.5 m cell
Coverage slabCoverage() {
    Coverage coverage{
        .minX = -10, .maxX = 10, .minZ = -10, .maxZ = 10, .cell = 1.5, .cols = 14, .rows = 14, .sums = {}};
    for (int32_t j = 0; j <= coverage.rows; j++) {
        for (int32_t i = 0; i <= coverage.cols; i++) coverage.sums.push_back(i * j);
    }
    return coverage;
}

// A site falling 0.1 m a metre east and 0.05 a metre south
double slope(const Point& p) {
    const auto [e, s] = metresOf(p);
    return 100 - 0.1 * e - 0.05 * s;
}

// The same site with a podium 4 m high on it, as lidar bare earth keeps one
double podium(const Point& p) {
    const auto [e, s] = metresOf(p);
    return slope(p) + (std::abs(e) < 11 && std::abs(s) < 11 ? 4 : 0);
}

std::optional<GroundFill> fillOver(const BareGround& bare) {
    return groundFill(slabCoverage(), [](double x, double zz) { return at(x, zz); }, 1, bare);
}

BareGround bareGround(double (*height)(const Point&)) {
    return [height](const Point& p) -> std::optional<double> {
        return height(p);
    };
}

// A 64-pixel z17 tile of a site
FloatElevation tileOf(double (*bare)(const Point&)) {
    return {64, 2, [bare](int32_t x, int32_t y) {
                return bare({(tx + x / 64.0) / n, (ty + y / 64.0) / n});
            }};
}

} // namespace

TEST(GroundFill, KeepsTheSlopeOfTheSite) {
    const auto fill = fillOver(bareGround(slope));
    ASSERT_TRUE(fill);
    for (const auto& [e, s] : std::vector<std::array<double, 2>>{{0, 0}, {-8, 5}, {9, -9}}) {
        EXPECT_NEAR(*fillAt(*fill, at(e, s)), slope(at(e, s)), 5e-3);
    }
}

TEST(GroundFill, TakesOutABumpTheModelStandsOnSpanningTheGroundRoundIt) {
    const auto fill = fillOver(bareGround(podium));
    ASSERT_TRUE(fill);
    for (const auto& [e, s] : std::vector<std::array<double, 2>>{{0, 0}, {-8, 5}, {9, -9}}) {
        EXPECT_NEAR(*fillAt(*fill, at(e, s)), slope(at(e, s)), 5e-2);
    }
}

TEST(GroundFill, ReachesJustPastWhatTheModelCoversAndNoFurther) {
    const auto fill = fillOver(bareGround(slope));
    ASSERT_TRUE(fill);
    EXPECT_TRUE(fillAt(*fill, at(11, 0)));
    EXPECT_FALSE(fillAt(*fill, at(20, 0)));
    EXPECT_FALSE(fillAt(*fill, at(0, -20)));
}

TEST(GroundFill, WaitsForTheGroundRoundItToLoad) {
    EXPECT_FALSE(fillOver([](const Point& p) -> std::optional<double> {
        if (metresOf(p)[0] > 10) return std::nullopt;
        return slope(p);
    }));
}

TEST(GroundFill, BringsTheGroundUnderTheModelDownToTheFillAndLeavesTheRest) {
    auto tile = tileOf(podium);
    const auto before = tile.data;
    EXPECT_TRUE(fillTile(tile, {z, tx, ty}, *fillOver(bareGround(podium))));
    EXPECT_NEAR(tile.get(32, 32), slope({(tx + 0.5) / n, (ty + 0.5) / n}), 0.5);
    size_t changed = 0;
    for (size_t i = 0; i < before.size(); i++) changed += tile.data[i] != before[i];
    EXPECT_GT(changed, 0u);
    // About 25 m square of a 230 m tile
    EXPECT_LT(changed, tile.data.size() / 40);
}

TEST(GroundFill, NeverRaisesTheGround) {
    auto tile = tileOf([](const Point& p) { return podium(p) - 8; });
    EXPECT_FALSE(fillTile(tile, {z, tx, ty}, *fillOver(bareGround(slope))));
}

TEST(GroundFill, LeavesATileTheFillDoesNotReach) {
    auto tile = tileOf(podium);
    EXPECT_FALSE(fillTile(tile, {z, tx + 2, ty}, *fillOver(bareGround(podium))));
}
