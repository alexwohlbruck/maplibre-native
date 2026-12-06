#include <mln/test/util.hpp>

#include <mln/decks/tile_zoom.hpp>

#include <cmath>
#include <numbers>

using namespace mln::decks;

namespace {

TileZoomFrame view(double pitch) {
    return tileZoomFrame(19, 36.87 * std::numbers::pi / 180, pitch * std::numbers::pi / 180, 700, 512 * std::exp2(19));
}

} // namespace

TEST(TileZoom, TheCentreOfAFlatViewLoadsAtItsOwnZoom) {
    const auto frame = view(0);
    EXPECT_NEAR(tileZoomAt(frame, 0, frame[3]), 19 - std::log2(std::cos(18.435 * std::numbers::pi / 180)), 0.005);
}

TEST(TileZoom, APitchedViewLoadsLowerZoomsTheFartherAPointIsFromTheCamera) {
    const auto frame = view(75);
    const auto at = [&](double across) {
        return tileZoomAt(frame, across, frame[3]);
    };
    EXPECT_GT(at(frame[1] * 0.2), at(frame[1]));
    EXPECT_LT(at(frame[1] * 4), at(frame[1]) - 2);
}
