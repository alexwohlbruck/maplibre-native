#pragma once

#include <string_view>

namespace mln {
namespace decks {

/// Whether a layer draws a bridge flat on the ground, which a deck stands in for: bridge ways and areas, and the lane
/// geometry served for them. Muted, not hidden, while the decks cover, so their tiles keep loading.
bool isFlatBridge(std::string_view id, std::string_view type, std::string_view sourceLayer);

/// Whether a layer places basemap road names or arrows, which are left out wherever a deck stands over them.
bool isFlatBridgeLabel(std::string_view type, std::string_view sourceLayer);

} // namespace decks
} // namespace mln
