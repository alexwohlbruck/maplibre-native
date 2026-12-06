#pragma once

#include <mln/decks/tile_pieces.hpp>
#include <mln/renderer/bucket.hpp>
#include <mln/renderer/bucket_parameters.hpp>

#include <memory>
#include <string>
#include <vector>

namespace mln {

namespace style {
class Filter;
} // namespace style

/// A tile's bridge decks as the deck layer reads them: the baked pieces in its field 20, and the decks it lists that
/// have no mesh.
class DeckBucket final : public Bucket {
public:
    /// The tile's decks, or null when it has neither pieces nor `bridge_decks` features. `decksLayer` is the layer's
    /// source-layer in the tile, null when the tile has none.
    static std::shared_ptr<DeckBucket> create(const GeometryTileData&,
                                              const GeometryTileLayer* decksLayer,
                                              const style::Filter&,
                                              const BucketParameters&);

    void upload(gfx::UploadPass&) override { uploaded = true; }
    bool hasData() const override { return pieces || !missing.empty(); }

    /// The decoded pieces, shared with every bucket read from the same bytes; null when the tile carries none.
    std::shared_ptr<const decks::TilePieces> pieces;
    /// Ids of the decks the tile lists without a baked mesh: their bridges can only be drawn flat.
    std::vector<std::string> missing;

private:
    DeckBucket() = default;
};

} // namespace mln
