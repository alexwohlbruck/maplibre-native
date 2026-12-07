#include <mln/test/util.hpp>
#include <mln/objects/births.hpp>

using namespace mln::objects;

// The web's `births.test.ts`.
namespace {
auto fresh(double born) {
    return [born] { return born; };
}
} // namespace

TEST(ObjectBirths, AStandingPlantKeepsItsBirth) {
    Births births;
    births.begin(0);
    EXPECT_EQ(0.2, births.of(1, fresh(0.2)).born);
    births.begin(100);
    const auto again = births.of(1, fresh(100.2));
    EXPECT_EQ(0.2, again.born);
    EXPECT_FALSE(again.isNew);
}

TEST(ObjectBirths, MissingFromACoupleOfGathersIsStillStanding) {
    Births births;
    births.begin(0);
    births.of(1, fresh(0));
    births.begin(10);
    births.begin(20);
    births.begin(30);
    EXPECT_FALSE(births.of(1, fresh(30)).isNew);
}

TEST(ObjectBirths, MissingFromAQuickRunOfGathersIsStillStanding) {
    Births births;
    births.begin(0);
    births.of(1, fresh(0));
    for (int i = 1; i <= 6; i++) births.begin(i * 0.2);
    EXPECT_FALSE(births.of(1, fresh(1.2)).isNew);
}

TEST(ObjectBirths, BackInViewGrowsInAgain) {
    Births births;
    births.begin(0);
    births.of(1, fresh(0));
    for (int i = 1; i <= 4; i++) births.begin(i * 2);
    const auto back = births.of(1, fresh(8.1));
    EXPECT_EQ(8.1, back.born);
    EXPECT_TRUE(back.isNew);
}

TEST(ObjectBirths, ALongPauseDoesNotMakeStandingPlantsNew) {
    Births births;
    births.begin(0);
    births.of(1, fresh(0));
    births.begin(600);
    EXPECT_FALSE(births.of(1, fresh(600)).isNew);
}

TEST(ObjectBirths, ClearingMakesEveryPlantGrowInAgain) {
    Births births;
    births.begin(0);
    births.of(1, fresh(0));
    births.clear();
    births.begin(1);
    EXPECT_TRUE(births.of(1, fresh(1)).isNew);
}

TEST(ObjectBirths, CaughtLeavingGrowsBackFromWhatIsLeft) {
    Births births;
    births.begin(0);
    births.of(1, fresh(0));
    births.leave(1, 10);
    const double now = 10 + growSeconds / 2;
    births.begin(now);
    const auto back = births.of(1, fresh(99));
    EXPECT_TRUE(back.isNew);
    EXPECT_NEAR(leftAfter(growSeconds / 2), grownAfter(now - back.born), 1e-9);
}

TEST(ObjectBirths, FinishedLeavingGrowsInFromNothing) {
    Births births;
    births.begin(0);
    births.of(1, fresh(0));
    births.leave(1, 10);
    births.begin(10 + growSeconds);
    const auto back = births.of(1, fresh(20));
    EXPECT_EQ(20, back.born);
    EXPECT_TRUE(back.isNew);
}
