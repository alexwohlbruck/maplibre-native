#pragma once

#include <mln/decks/mesh_file.hpp>
#include <mln/terrain/footprint_carve.hpp>

#include <map>
#include <span>
#include <string>

namespace mln {
namespace decks {

/// The ground carved away over a deck that runs under a roof (the web's `roofs.ts`): down to the deck's own ground
/// under its width, banking back up to the roof beside it.

/// A cut under each roofed deck, keyed by its first point as `x,y`.
std::map<std::string, terrain::Footprint> roofCuts(std::span<const Stand* const>);

} // namespace decks
} // namespace mln
