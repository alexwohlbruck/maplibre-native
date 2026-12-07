#pragma once

namespace mln {
namespace style {

/// The keys Parchment reads from a layer's `metadata`, which change how the layer draws. Other keys are ignored.
struct LayerMetadata {
    /// `parchment:decal`, any truthy value: icons shrink with distance as the map does
    bool decal = false;
    /// `parchment:horizon-fade`, off only for exactly `false`: lines, symbols and circles fade toward the horizon
    bool horizonFade = true;
    /// `parchment:tile-fade`, a positive number of milliseconds: fills and lines fade in on a newly arrived tile
    double tileFadeDuration = 0;
    /// `parchment:band` of exactly "route": a trip's own line, drawn among the raised overlay lines over the decks
    bool routeBand = false;

    bool operator==(const LayerMetadata&) const = default;
};

} // namespace style
} // namespace mln
