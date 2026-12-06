#pragma once

#include <mln/decks/mesh_file.hpp>
#include <mln/decks/tile_pieces.hpp>
#include <mln/gfx/drawable.hpp>
#include <mln/renderer/render_layer.hpp>
#include <mln/style/layers/deck_layer_impl.hpp>
#include <mln/tile/tile_id.hpp>

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace mln {

/// Draws a `parchment-decks` layer: picks the detail tiles whose pieces draw, holds parents until their children's
/// pieces stand in for them, decides whether the decks cover the flat bridges, keeps meshes within a GPU budget and
/// uploads them a few megabytes a frame.
class RenderDeckLayer final : public RenderLayer {
public:
    explicit RenderDeckLayer(Immutable<style::DeckLayer::Impl>);
    ~RenderDeckLayer() override;

    /// What the map is told: the decks drawn changed (`version`), or whether they cover.
    struct Change {
        uint64_t version;
        bool covered;
    };
    /// The change since it was last taken, if any.
    std::optional<Change> takeChange();
    /// Pieces wait for upload, so another frame is wanted.
    bool hasPendingWork() const { return pending; }

    bool is3D() const override { return true; }

private:
    struct Part {
        uint8_t zoom = 0;
        uint64_t sequence = 0;
        std::shared_ptr<const decks::TilePieces> owner;
        const decks::DeckMesh* mesh = nullptr;
        decks::Bounds extent{};
        std::size_t bytes = 0;
        std::vector<util::SimpleIdentity> drawables;
    };
    struct TileEntry {
        std::shared_ptr<const decks::TilePieces> pieces;
        std::vector<std::string> missing;
    };

    void transition(const TransitionParameters&) override {}
    void evaluate(const PropertyEvaluationParameters&) override;
    bool hasTransition() const override { return false; }
    bool hasCrossfade() const override { return false; }
    void prepare(const LayerPrepareParameters&) override;
    void update(gfx::ShaderRegistry&,
                gfx::Context&,
                const TransformState&,
                const std::shared_ptr<UpdateParameters>&,
                const PaintParameters&,
                const RenderTree&,
                UniqueChangeRequestVec&) override;
    std::size_t removeAllDrawables() override;

    bool uploadPart(gfx::Context&, Part&);
    void evict(const std::string& id);

    const style::DeckLayer::Impl& impl() const;

    gfx::ShaderProgramBasePtr shader;
    std::map<CanonicalTileID, TileEntry> tiles;
    std::set<CanonicalTileID> drawnTiles;
    std::map<std::string, Part> parts;
    std::size_t residentBytes = 0;
    uint64_t sequence = 0;
    bool sourceLoaded = false;
    bool still = false;
    bool covered = false;
    bool pending = false;
    std::string displayed;
    uint64_t version = 0;
    std::optional<Change> change;
};

} // namespace mln
