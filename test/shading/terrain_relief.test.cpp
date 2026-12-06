#include <mln/test/util.hpp>

#include <mln/shading/terrain_relief.hpp>
#include <mln/style/position.hpp>

#include <cmath>
#include <numbers>

using namespace mln::shading;

namespace {
std::array<float, 3> cartesian(float r, float azimuth, float polar) {
    std::array<float, 3> spherical{r, azimuth, polar};
    return mln::style::Position(spherical).getCartesian();
}
} // namespace

TEST(TerrainRelief, ShadesNothingWithoutAStrength) {
    EXPECT_EQ(terrainRelief(cartesian(1.15f, 210, 30), 0.5f, 0, 10, 400).light[3], 0);
    EXPECT_EQ(terrainRelief(cartesian(1.15f, 210, 30), 0.5f, -1, 10, 400).light[3], 0);
}

TEST(TerrainRelief, PointsAUnitLightTheWayTheExtrusionsAreLit) {
    const auto light = terrainRelief(cartesian(1.15f, 90, 60), 0.5f, 1, 10, 400).light;
    EXPECT_NEAR(std::hypot(light[0], light[1], light[2]), 1, 1e-6);
    EXPECT_NEAR(light[2], 0.5, 1e-6);
    EXPECT_EQ(light[3], 1);
}

TEST(TerrainRelief, MeasuresATileUnitInMetresNarrowerTowardThePoles) {
    const auto equator = terrainRelief(cartesian(1.15f, 0, 30), 0.5f, 1, 0, 0).scale;
    EXPECT_NEAR(equator[0] * 8192.0, 2 * std::numbers::pi * 6371008.8, 1);
    EXPECT_EQ(equator[1], 0.5f);
    EXPECT_LT(terrainRelief(cartesian(1.15f, 0, 30), 0.5f, 1, 2, 0).scale[0], equator[0] / 4);
}
