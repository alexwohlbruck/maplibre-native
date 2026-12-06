#include <mln/test/util.hpp>

#include <mln/decks/deck_cover.hpp>

using namespace mln::decks;

namespace {

CoverInputs view() {
    return {.missing = false, .failed = false, .wanted = 3, .resident = 3, .settled = true};
}

CoverInputs with(void (*change)(CoverInputs&)) {
    auto inputs = view();
    change(inputs);
    return inputs;
}

} // namespace

TEST(DeckCover, CoversOnceEveryWantedMeshIsDrawable) {
    EXPECT_TRUE(deckCover(false, view()));
    EXPECT_FALSE(deckCover(false, with([](CoverInputs& v) { v.resident = 2; })));
}

TEST(DeckCover, ADeckComingIntoViewKeepsTheCoverWhileItsMeshLoads) {
    EXPECT_TRUE(deckCover(true, with([](CoverInputs& v) { v.resident = 2; })));
}

TEST(DeckCover, AViewWithNoneOfItsDecksLoadedShowsTheFlatBridges) {
    EXPECT_FALSE(deckCover(true, with([](CoverInputs& v) { v.resident = 0; })));
}

TEST(DeckCover, ADeckWithoutAMeshOrAFailedOneFallsBackToFlatBridges) {
    EXPECT_FALSE(deckCover(true, with([](CoverInputs& v) { v.missing = true; })));
    EXPECT_FALSE(deckCover(true, with([](CoverInputs& v) { v.failed = true; })));
}

TEST(DeckCover, AnEmptyViewUncoversOnlyOnceItsDeckTilesHaveLoaded) {
    EXPECT_TRUE(deckCover(true, with([](CoverInputs& v) {
                              v.wanted = 0;
                              v.resident = 0;
                              v.settled = false;
                          })));
    EXPECT_FALSE(deckCover(true, with([](CoverInputs& v) {
                               v.wanted = 0;
                               v.resident = 0;
                           })));
}
