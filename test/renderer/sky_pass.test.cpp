#include <mln/test/util.hpp>

#include <mln/map/transform.hpp>
#include <mln/renderer/sky_pass.hpp>

#include <cmath>
#include <numbers>

using namespace mln;

namespace {

TransformState view(double pitch, double roll = 0) {
    Transform transform;
    transform.resize({256, 256});
    transform.setMaxPitch(85);
    transform.jumpTo(CameraOptions().withZoom(14).withPitch(pitch).withRoll(roll));
    return transform.getState();
}

shaders::SkyDrawableUBO uniformsAt(double pitch, double roll = 0) {
    return SkyPass::uniformsFor(view(pitch, roll), 2, Color::blue(), Color::white(), Color::red(), 0.5f);
}

} // namespace

// Pitched past the far plane's reach, the sky starts where the far plane cuts the ground: a pixel short of the
// horizon of a camera that sees almost to infinity
TEST(SkyPass, StartsWhereTheFarPlaneCutsTheGround) {
    const auto state = view(75);
    const double cameraToCenter = state.getCameraToCenterDistance();
    const double cosPitch = std::cos(state.getPitch());
    const double expected = cameraToCenter * (cosPitch - cameraToCenter * cosPitch / state.getFarZ()) /
                                std::sin(state.getPitch()) -
                            1;

    const auto ubo = uniformsAt(75);
    EXPECT_NEAR(128 - expected, ubo.horizon[1] / 2, 1e-3);
    EXPECT_FLOAT_EQ(128, ubo.horizon[0] / 2);
    EXPECT_FLOAT_EQ(0.5f * 128 * 2, ubo.sky_horizon_blend);
    EXPECT_FLOAT_EQ(512, ubo.framebuffer_height);
    EXPECT_EQ((std::array<float, 4>{1, 0, 0, 1}), ubo.fog_color);
}

// Looking straight down, GL JS's Mercator horizon puts the sky far above the view
TEST(SkyPass, LookingDownTheSkyIsOutOfView) {
    EXPECT_LT(uniformsAt(0).horizon[1], -1000);
}

// A rolled camera tilts the horizon: up the sky turns with it
TEST(SkyPass, TurnsWithTheRoll) {
    const auto ubo = uniformsAt(75, 90);
    EXPECT_NEAR(-1, ubo.horizon_normal[0], 1e-6);
    EXPECT_NEAR(0, ubo.horizon_normal[1], 1e-6);
}
