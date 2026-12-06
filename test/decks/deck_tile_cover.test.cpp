#include <mln/test/util.hpp>

#include <mln/decks/deck_tile_cover.hpp>
#include <mln/decks/mesh_segments.hpp>

#include <set>

using namespace mln;
using namespace mln::decks;

TEST(DeckTileCover, ATileTakesItsPiecesFromItselfOrItsAncestorAtTheDeckZooms) {
    EXPECT_EQ(deckTileOf({15, 100, 200}), CanonicalTileID(15, 100, 200));
    EXPECT_EQ(deckTileOf({18, 401, 803}), CanonicalTileID(16, 100, 200));
}

TEST(DeckTileCover, ChildrenDrawOnlyOnceAllOfThemAreHeld) {
    const CanonicalTileID parent{14, 10, 10};
    const auto children = parent.children();
    std::set<CanonicalTileID> held(children.begin(), children.end());
    const HeldTile holds = [&](const CanonicalTileID& id) {
        return held.contains(id);
    };
    EXPECT_TRUE(childrenDrawn(parent, holds));
    held.erase(children[3]);
    EXPECT_FALSE(childrenDrawn(parent, holds));
    // A missing child stands in for by all of its own children.
    for (const auto& grandchild : children[3].children()) held.insert(grandchild);
    EXPECT_TRUE(childrenDrawn(parent, holds));
    EXPECT_FALSE(childrenDrawn({16, 1, 1}, holds));
}

TEST(DeckTileCover, ATileIsCoveredByItselfAnAncestorOrItsChildren) {
    const CanonicalTileID tile{16, 40, 40};
    std::set<CanonicalTileID> held;
    const HeldTile holds = [&](const CanonicalTileID& id) {
        return held.contains(id);
    };
    EXPECT_FALSE(coveredBy(tile, holds));
    held = {{14, 10, 10}};
    EXPECT_TRUE(coveredBy(tile, holds));
    held = {{13, 5, 5}};
    EXPECT_FALSE(coveredBy(tile, holds));
    const CanonicalTileID parent{15, 20, 20};
    const auto children = parent.children();
    held = std::set<CanonicalTileID>(children.begin(), children.end());
    EXPECT_TRUE(coveredBy(parent, holds));
}

TEST(DeckTileCover, BoundsAreInMercatorUnits) {
    const auto b = tileBounds({1, 1, 0});
    EXPECT_EQ(b.minX, 0.5);
    EXPECT_EQ(b.maxX, 1);
    EXPECT_EQ(b.minY, 0);
    EXPECT_EQ(b.maxY, 0.5);
    EXPECT_TRUE(meets(b, tileBounds({2, 2, 1})));
    EXPECT_FALSE(meets(b, tileBounds({2, 0, 0})));
}

TEST(MeshSegments, KeepsEachRangesTrianglesInOrderWithin16BitIndices) {
    DeckMesh mesh{};
    const uint32_t count = 70000;
    mesh.vertices.resize(count);
    for (uint32_t i = 0; i < count; i++) mesh.vertices[i].position = {float(i), 0, 0};
    for (uint32_t i = 0; i + 2 < count; i += 3) mesh.indices.insert(mesh.indices.end(), {i, i + 1, i + 2});
    mesh.indices.insert(mesh.indices.end(), {0, 1, 69998});
    const auto paint = static_cast<uint32_t>(mesh.indices.size() - 3);
    mesh.ranges = {.paintFrom = paint, .railsFrom = paint + 3, .routesFrom = paint + 3};

    const auto out = segmentMesh(mesh);
    ASSERT_EQ(out.ranges[0].size(), 2u);
    ASSERT_EQ(out.ranges[1].size(), 1u);
    EXPECT_TRUE(out.ranges[2].empty());
    std::vector<float> drawn;
    for (const auto& range : out.ranges) {
        for (const auto& segment : range) {
            EXPECT_LE(segment.vertexLength, 65536u);
            for (std::size_t i = 0; i < segment.indexLength; i++) {
                const auto local = out.indices[segment.indexOffset + i];
                ASSERT_LT(local, segment.vertexLength);
                drawn.push_back(out.vertices[segment.vertexOffset + local].position[0]);
            }
        }
    }
    ASSERT_EQ(drawn.size(), mesh.indices.size());
    for (std::size_t i = 0; i < drawn.size(); i++) EXPECT_EQ(drawn[i], float(mesh.indices[i])) << i;
}
