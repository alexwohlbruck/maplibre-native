#include <mln/test/util.hpp>

#include <mln/globe/globe_sky_math.hpp>

using namespace mln;
using namespace mln::globe;

namespace {
// Expected values come from the web's TypeScript (globeSunDirection, moonPosition, galacticRotation, meterExposure,
// Exposure) for the same instants.
globe::Clock::time_point at(int64_t ms) {
    return globe::Clock::time_point(std::chrono::milliseconds(ms));
}
constexpr int64_t solstice = 1782043200000;  // 2026-06-21T12:00Z
constexpr int64_t december = 1796527800000; // 2026-12-06T03:30Z
} // namespace

// The solar position is a long series in double; the TypeScript and C++ libm differ in the last digits.
TEST(GlobeSkyMath, SunDirection) {
    const auto june = sunDirection(at(solstice));
    EXPECT_NEAR(june[0], 0.00798028789920008, 1e-9);
    EXPECT_NEAR(june[1], 0.39777802663623857, 1e-9);
    EXPECT_NEAR(june[2], 0.9174469775035643, 1e-9);
    const auto dec = sunDirection(at(december));
    EXPECT_NEAR(dec[0], 0.7547888531706676, 1e-9);
    EXPECT_NEAR(dec[1], -0.3815055807163599, 1e-9);
    EXPECT_NEAR(dec[2], -0.5336171652145207, 1e-9);
}

TEST(GlobeSkyMath, MoonPosition) {
    const auto june = moonPosition(at(solstice));
    EXPECT_NEAR(june[0], 60.01597714062422, 1e-9);
    EXPECT_NEAR(june[1], 1.2580181940797603, 1e-9);
    EXPECT_NEAR(june[2], 5.455357957541307, 1e-9);
    const auto dec = moonPosition(at(december));
    EXPECT_NEAR(dec[0], 58.1384573850195, 1e-9);
    EXPECT_NEAR(dec[1], -21.354944413833987, 1e-9);
    EXPECT_NEAR(dec[2], -1.336396851283027, 1e-9);
}

TEST(GlobeSkyMath, GalacticRotation) {
    // The web keeps the matrix in a Float32Array.
    const std::array<double, 9> june = {0.04218688979744911,
                                        -0.5005165338516235,
                                        0.8646984696388245,
                                        -0.48383501172065735,
                                        0.746982216835022,
                                        0.4559837877750397,
                                        -0.8741418123245239,
                                        -0.43760794401168823,
                                        -0.21065457165241241};
    const auto matrix = galacticRotation(at(solstice));
    for (size_t i = 0; i < 9; ++i) EXPECT_NEAR(matrix[i], june[i], 1e-7) << i;
}

TEST(GlobeSkyMath, MeterExposure) {
    const mat4 inverse = {{0.33333271733717806,
                           0,
                           0,
                           0,
                           0,
                           0.33333271733717806,
                           0,
                           0,
                           0,
                           0,
                           -14.850000000000001,
                           -4.95,
                           0,
                           0,
                           14.149999999999999,
                           5.05}};
    EXPECT_NEAR(meterExposure(inverse, {{0, 0, 1}}), 1, 1e-12);
    EXPECT_NEAR(meterExposure(inverse, {{0, 0, -1}}), 2.9, 1e-12);
    EXPECT_NEAR(meterExposure(inverse, {{1, 0, 0}}), 1.605230439892996, 1e-12);
}

TEST(GlobeSkyMath, ExposureEases) {
    Exposure exposure;
    const std::array<std::array<double, 2>, 8> steps = {
        {{2.9, 0}, {2.9, 16}, {2.9, 116}, {2.9, 216}, {1, 316}, {1, 416}, {1, 10000}, {1, 10050}}};
    const std::array<double, 8> expected = {1,
                                            1.046198303591636,
                                            1.3105431601531943,
                                            1.537193476178979,
                                            1.3600915556823383,
                                            1.24137658818203,
                                            1.1617995657021039,
                                            1.132470280274974};
    for (size_t i = 0; i < steps.size(); ++i) {
        EXPECT_NEAR(exposure.update(steps[i][0], steps[i][1]), expected[i], 1e-12) << i;
        EXPECT_FALSE(exposure.settled()) << i;
    }
}
