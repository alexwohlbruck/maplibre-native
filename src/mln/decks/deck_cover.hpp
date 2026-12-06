#pragma once

#include <cstddef>

namespace mln {
namespace decks {

struct CoverInputs {
    /// A deck in view has no baked mesh, so its bridge can only be drawn flat.
    bool missing;
    /// A mesh in view failed to load or decode.
    bool failed;
    std::size_t wanted;
    std::size_t resident;
    /// The deck tiles for the view have loaded, so `wanted` is complete.
    bool settled;
};

/// Whether the decks stand in for the flat bridges. Once they do, they keep on while further meshes load, as long as
/// one of the view's decks is drawn.
constexpr bool deckCover(bool covered, const CoverInputs& view) {
    if (view.missing || view.failed) return false;
    if (!view.wanted) return view.settled ? false : covered;
    return view.resident == view.wanted || (covered && view.resident > 0);
}

} // namespace decks
} // namespace mln
