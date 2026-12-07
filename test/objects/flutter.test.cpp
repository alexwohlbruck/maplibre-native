#include <mln/test/util.hpp>

#include <mln/objects/flutter.hpp>

using namespace mln::objects;

TEST(Flutter, WavesOnceAfterASettleThenHoldsStill) {
    Flutter flutter;
    flutter.settle(10);
    EXPECT_TRUE(flutter.running(10));
    EXPECT_FLOAT_EQ(0, flutter.gain(10));
    EXPECT_FLOAT_EQ(1, flutter.gain(10 + Flutter::fadeInSeconds));
    EXPECT_FLOAT_EQ(0.5f, flutter.gain(10 + Flutter::seconds - Flutter::fadeOutSeconds / 2));
    EXPECT_FALSE(flutter.running(10 + Flutter::seconds));
    EXPECT_FLOAT_EQ(0, flutter.gain(10 + Flutter::seconds));

    // The same settle does not start another.
    flutter.settle(20);
    EXPECT_FALSE(flutter.running(20));
}

TEST(Flutter, AMoveStopsItAndArmsTheNextSettle) {
    Flutter flutter;
    flutter.settle(0);
    flutter.moved();
    EXPECT_FALSE(flutter.running(1));
    EXPECT_TRUE(flutter.armedToStart());
    flutter.settle(5);
    EXPECT_TRUE(flutter.running(6));
}

TEST(Flutter, StoppingDoesNotArm) {
    Flutter flutter;
    flutter.settle(0);
    flutter.stop();
    EXPECT_FALSE(flutter.running(1));
    EXPECT_FALSE(flutter.armedToStart());
}
