#pragma once

#include <mln/util/color.hpp>

#include <optional>
#include <string>

namespace mln {

/// The colours the tunnel portals are drawn in; the defaults are the web's light theme
struct TunnelPalette {
    /// A road's floor
    Color surface{0.47f, 0.492f, 0.53f, 1.0f};
    /// The walls, the headwall and the bore; a path's floor, and a rail's at 80%
    Color concrete{0.88f, 0.88f, 0.9f, 1.0f};
    /// The tops of the walls and the headwall
    Color parapet{0.96f, 0.96f, 0.97f, 1.0f};

    bool operator==(const TunnelPalette&) const = default;
};

/// Road tunnels cut into the terrain (`Map::setTunnels`). Drawn only while the style has terrain and the map's 3D
/// objects are drawn; from street zoom (15), where the flat tunnel lines are muted under them.
struct TunnelOptions {
    /// Barrelman's `tunnel_cuts` tiles, `{z}/{x}/{y}` filled in; read at zoom 14
    std::string tunnelCutsURL;
    /// The layer the tunnels are drawn under; the top of the style when unset or missing
    std::optional<std::string> beforeLayerID;
    TunnelPalette palette;
    /// Whether the map's 3D objects are drawn: the tunnels are drawn with them, as on the web
    bool objects = true;

    bool operator==(const TunnelOptions&) const = default;
};

} // namespace mln
