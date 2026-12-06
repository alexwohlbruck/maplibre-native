#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace mln {

/// The materials a deck mesh's palette slots name, in slot order.
inline constexpr std::array<std::string_view, 19> deckMaterials = {"surface",
                                                                   "concrete",
                                                                   "parapet",
                                                                   "track",
                                                                   "deck",
                                                                   "lowRoad",
                                                                   "lowMajor",
                                                                   "lowHighway",
                                                                   "lowPath",
                                                                   "walkway",
                                                                   "rail",
                                                                   "white",
                                                                   "yellow",
                                                                   "green",
                                                                   "red",
                                                                   "route",
                                                                   "routeCasing",
                                                                   "travelled",
                                                                   "travelledCasing"};

/// A colour for each deck material, rgb from 0 to 1, in `deckMaterials` order.
struct DeckPalette {
    std::array<std::array<float, 3>, deckMaterials.size()> colors;

    /// The web's light palette for the default map style.
    static DeckPalette light();
    /// The colour of a material by name, if it is one.
    std::array<float, 3>* find(std::string_view material);

    bool operator==(const DeckPalette&) const = default;
};

/// How the map draws bridges as 3D decks (`Map::setDecks`).
struct DeckOptions {
    /// The vector source whose tiles carry the deck pieces: its tiles are requested with `decks=1`.
    std::string detailSourceID;
    /// The source layer listing the decks, and whether each has a baked mesh.
    std::string deckSourceLayer = "bridge_decks";
    /// The layer the decks are drawn under. Empty or missing: the style's `parchment:object-anchor` metadata, or the
    /// first symbol layer without it.
    std::string beforeLayerID;
    /// Off, the decks still decide whether they cover the flat bridges, but draw nothing.
    bool drawn = true;
    /// Below 1 the decks draw see-through and write no depth.
    float opacity = 1;
    /// Whether the map draws lane-level roads: the decks take their street-zoom paint from 16 to 16.6 only then.
    bool hdRoads = true;
    /// The deck colours; the style's `parchment:deck-palette` metadata, or the light palette, when empty.
    std::optional<DeckPalette> palette;

    bool operator==(const DeckOptions&) const = default;
};

} // namespace mln
