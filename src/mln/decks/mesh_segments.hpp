#pragma once

#include <mln/decks/mesh_file.hpp>

#include <array>
#include <cstdint>
#include <vector>

namespace mln {
namespace decks {

/// The index ranges a part draws apart: the deck, its paint, its rails, then routes laid on it.
enum class MeshRange : uint8_t {
    Deck,
    Paint,
    Rails,
    Routes
};
inline constexpr std::size_t meshRangeCount = 4;

/// A mesh cut for 16-bit indices: each range's triangles, in their order, in runs of at most 65,536 vertices each.
struct MeshSegments {
    struct Segment {
        std::size_t vertexOffset;
        std::size_t vertexLength;
        std::size_t indexOffset;
        std::size_t indexLength;
    };
    std::vector<DeckVertex> vertices;
    std::vector<uint16_t> indices;
    std::array<std::vector<Segment>, meshRangeCount> ranges;
};

MeshSegments segmentMesh(const DeckMesh&);

/// Where a mesh's vertices lie on the map, in mercator units.
Bounds extentOf(const DeckMesh&);

} // namespace decks
} // namespace mln
