#pragma once

#include <mln/map/decks.hpp>

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>

namespace mln {

class SymbolClip;

namespace style {
class Style;
} // namespace style

namespace decks {
struct DeckLabels;
} // namespace decks

/// Keeps the deck layer in the style while decks are on and terrain is, and mutes the flat bridges while the decks
/// cover them (the web's `applyDecks`). Runs on the map thread.
class DecksController {
public:
    static constexpr const char* layerID = "parchment-decks";

    void setOptions(std::optional<DeckOptions>);
    const std::optional<DeckOptions>& getOptions() const { return options; }
    bool isCovered() const { return covered; }

    void setRoute(const std::string& id, std::optional<DeckRoute>);
    void setTravelled(double metres);
    void setRouteColors(std::optional<DeckRouteColors>);
    /// The renderer's road labels over the decks; null for none.
    void setLabels(std::shared_ptr<const decks::DeckLabels>);
    /// The flat road labels' clip when it changed: the decks' ground, or none (null).
    std::optional<std::shared_ptr<const SymbolClip>> takeSymbolClip();

    /// Adds, updates or removes the layer and mutes or unmutes the flat bridges to match; returns whether the decks
    /// stopped covering because the layer went.
    bool sync(style::Style&);
    /// The renderer's word on the decks drawn.
    void onDecksChanged(style::Style&, bool covered);

private:
    void syncLayer(style::Style&, bool active);
    void syncMuting(style::Style&, bool cover);
    void syncLabels(style::Style&);
    void clearLabels(style::Style&);

    std::optional<DeckOptions> options;
    std::shared_ptr<const std::map<std::string, DeckRoute>> routes;
    double travelled = -1;
    std::optional<DeckRouteColors> routeColors;
    bool covered = false;
    bool syncing = false;
    /// The style's structure revision the last sync left it at; unset once an option changes
    std::optional<uint64_t> syncedRevision;
    /// Whether the last sync drew the decks
    bool drawing = false;
    /// A route, its colours or the metres travelled changed, which only the deck layer reads
    bool layerStale = false;
    std::set<std::string> mutedBridges;
    std::set<std::string> raisedLines;
    std::shared_ptr<const decks::DeckLabels> labels;
    std::shared_ptr<const decks::DeckLabels> labelsShown;
    std::set<std::string> raisedLabelLayers;
    std::optional<std::shared_ptr<const SymbolClip>> clipChange;
    bool clipping = false;
};

} // namespace mln
