#pragma once

#include <mln/map/decks.hpp>

#include <cstdint>
#include <optional>
#include <set>
#include <string>

namespace mln {

namespace style {
class Style;
} // namespace style

/// Keeps the deck layer in the style while decks are on and terrain is, and mutes the flat bridges while the decks
/// cover them (the web's `applyDecks`). Runs on the map thread.
class DecksController {
public:
    static constexpr const char* layerID = "parchment-decks";

    void setOptions(std::optional<DeckOptions>);
    const std::optional<DeckOptions>& getOptions() const { return options; }
    bool isCovered() const { return covered; }

    /// Adds, updates or removes the layer and mutes or unmutes the flat bridges to match; returns whether the decks
    /// stopped covering because the layer went.
    bool sync(style::Style&);
    /// The renderer's word on the decks drawn.
    void onDecksChanged(style::Style&, bool covered);

private:
    void syncLayer(style::Style&, bool active);
    void syncMuting(style::Style&, bool cover);

    std::optional<DeckOptions> options;
    bool covered = false;
    bool syncing = false;
    std::set<std::string> mutedBridges;
};

} // namespace mln
