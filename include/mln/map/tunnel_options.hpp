#pragma once

#include <mln/util/color.hpp>

#include <optional>
#include <string>

namespace mln {

/// The colours the tunnel portals are drawn in. Each one unset takes the deck material of the same name from the
/// style's `parchment:deck-palette` metadata, or the web's light palette without it.
struct TunnelPalette {
    /// A road's floor
    std::optional<Color> surface;
    /// The walls, the headwall and the bore; a path's floor, and a rail's at 80%
    std::optional<Color> concrete;
    /// The tops of the walls and the headwall
    std::optional<Color> parapet;

    bool operator==(const TunnelPalette&) const = default;
};

/// Road tunnels cut into the terrain (`Map::setTunnels`). Drawn only while the style has terrain and the map's 3D
/// objects are drawn; from street zoom (15), where the flat tunnel lines are muted under them.
struct TunnelOptions {
    /// Barrelman's `tunnel_cuts` tiles, `{z}/{x}/{y}` filled in; read at zoom 14
    std::string tunnelCutsURL;
    /// The layer the tunnels are drawn under. Unset or missing: the style's `parchment:object-anchor` metadata, or
    /// the top of the style without it
    std::optional<std::string> beforeLayerID;
    TunnelPalette palette;
    /// Whether the map's 3D objects are drawn: the tunnels are drawn with them, as on the web
    bool objects = true;

    bool operator==(const TunnelOptions&) const = default;
};

} // namespace mln
