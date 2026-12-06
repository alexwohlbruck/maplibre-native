#pragma once

#include <mln/util/feature.hpp>

#include <optional>
#include <string>

namespace mln {
namespace tunnels {

/// The flat tunnels, and the marks painted on them, which the portals replace from street zoom (the web's
/// `flat-tunnels.ts`). Muted through their opacity, and only where a tunnel runs underground: a passage under a
/// building is drawn as it was.

/// Whether a layer draws ways' tunnels: a line layer drawn for tunnels, or a basemap one drawing every way, tunnel or
/// not. `filter` is the layer's serialized filter, null for none.
bool isFlatTunnel(const std::string& type, const std::string& sourceLayer, const Value& filter);

/// Whether a line layer is drawn at its own depth (the cycling ways and transit ribbons), so it is never muted
bool elevatesLine(const std::string& type, const std::string& sourceLayer);

/// A flat tunnel layer's `line-opacity`, put out from street zoom where its tunnel is underground. `opacity` is the
/// layer's own, nullopt where it has none.
Value mutedTunnelOpacity(const std::optional<Value>& opacity, const std::string& sourceLayer);

} // namespace tunnels
} // namespace mln
