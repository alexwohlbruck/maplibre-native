#pragma once

#include <mln/util/color.hpp>
#include <mln/util/geo.hpp>

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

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
    /// The basemap source whose road names and one-way arrows are raised onto the decks; empty for none.
    std::string labelSourceID = "openmaptiles";

    bool operator==(const DeckOptions&) const = default;
};

/// Metres along a route, from and to.
using DeckRouteSpan = std::array<double, 2>;

/// A route laid over the decks it rides (`Map::setDeckRoute`), as the web lays its trip and guidance routes.
struct DeckRoute {
    /// The line as drawn.
    std::vector<LatLng> line;
    /// Metres along the route at each point of `line`, so its travelled part is drawn apart and the stretches laid
    /// are reported; empty for a route without a measure.
    std::vector<double> distances;
    /// Metres right of its line the route is drawn.
    double offset = 0;
    /// The stretches of a measured route that may ride a deck; empty: anywhere a deck runs its way.
    std::vector<DeckRouteSpan> rides;

    bool operator==(const DeckRoute&) const = default;
};

/// The colours routes are laid over the decks in (`Map::setDeckRouteColors`); unset, the palette's.
struct DeckRouteColors {
    Color route;
    Color casing;

    bool operator==(const DeckRouteColors&) const = default;
};

} // namespace mln
