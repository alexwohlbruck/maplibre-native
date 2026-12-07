#pragma once

#include <mln/map/tunnel_options.hpp>
#include <mln/util/feature.hpp>

#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace mln {

namespace style {
class Style;
} // namespace style

namespace tunnels {

/// Keeps the style in line with `Map::setTunnels`, on the map thread (the web's `applyDecks` for the tunnels, and
/// `muteFlatTunnels`): while the style has terrain and the map's 3D objects are drawn, a hidden vector source of the
/// cut tiles and the `parchment-tunnels` layer drawing them, and every flat tunnel line's opacity muted from street
/// zoom. Otherwise neither, and each muted opacity back as it was.
class TunnelController {
public:
    static constexpr const char* sourceID = "parchment:tunnel-cuts";
    static constexpr const char* layerID = "parchment-tunnels";

    void setOptions(std::optional<TunnelOptions>);
    const std::optional<TunnelOptions>& getOptions() const { return options; }

    /// Bring the style in line; called whenever it changes, so a layer added later is muted too
    void apply(style::Style&);
    /// A new style is loading: none of its layers is muted yet, and it has neither the source nor the layer
    void styleLoading();

private:
    void mute(style::Style&);
    void restore(style::Style&);

    std::optional<TunnelOptions> options;
    /// The cut tiles' URL the source was added with
    std::optional<std::string> sourceURL;
    /// Each muted layer's own opacity, nullopt where it had none
    std::unordered_map<std::string, std::optional<Value>> muted;
    /// Layers already judged, each once
    std::unordered_set<std::string> checked;
    bool applying = false;
    /// The style's revision the last apply left it at; unset once the options change
    std::optional<uint64_t> appliedRevision;
};

} // namespace tunnels
} // namespace mln
