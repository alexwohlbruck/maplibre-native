#pragma once

#include <mln/map/decks.hpp>
#include <mln/util/rapidjson.hpp>

#include <array>
#include <optional>
#include <string_view>

namespace mln {
namespace decks {

/// The style root metadata key the web style export writes the theme's deck palette to.
inline constexpr std::string_view paletteMetadataKey = "parchment:deck-palette";
/// The style root metadata key naming the layer the 3D objects (decks, tunnels) go under: the web's first label layer.
inline constexpr std::string_view objectAnchorMetadataKey = "parchment:object-anchor";

/// An `hsl(h, s%, l%)` colour as rgb from 0 to 1.
std::array<float, 3> hsl(std::string_view);

/// A palette from `{"material": [r, g, b] | "hsl(...)", ...}`, each material missing taking the light palette's
/// colour; none when the value is not an object.
std::optional<DeckPalette> parsePalette(const JSValue&);

} // namespace decks
} // namespace mln
