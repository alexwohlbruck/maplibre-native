#pragma once

#include <mln/renderer/render_source.hpp>
#include <mln/tile/tile_id.hpp>
#include <mln/util/chrono.hpp>

#include <functional>
#include <map>
#include <set>

namespace mln {

class LayerPrepareParameters;

/// When each tile first drew a layer that fades in by tile (`parchment:tile-fade`), so its content eases in rather
/// than appearing whole. A tile taking over from a loaded parent or child already drawing the layer does not fade:
/// that area was never empty. One per layer.
class TileFades {
public:
    /// Takes this frame's factor for each of the layer's tiles with a bucket. A still image draws every tile whole, and
    /// so does a map with terrain: its cached drapes would keep a tile at the opacity it was baked with.
    void update(const RenderTiles&, const style::Layer::Impl&, const LayerPrepareParameters&);

    /// Starts a frame: every factor this frame is taken at `now`. Forgets tiles undrawn for 3 s, so one that comes
    /// back from the tile cache decides again whether to fade.
    void beginFrame(TimePoint now);

    /// How far the tile has faded in, 0-1, over `duration`. `standsIn` is asked the first time the tile draws: whether
    /// a loaded relative already has the layer's data.
    float factor(const OverscaledTileID&, Duration duration, const std::function<bool()>& standsIn);

    /// The factor `factor` gave the tile this frame; 1 for a tile it was not asked about.
    float lastFactor(const OverscaledTileID&) const;

    /// Whether any tile drew mid-fade this frame, so the map draws another.
    bool isFading() const { return fading; }

private:
    struct Fade {
        TimePoint start;
        TimePoint seen;
        bool settled; // stood in for, so never faded
        float factor;
    };
    std::map<OverscaledTileID, Fade> fades;
    TimePoint now;
    TimePoint prunedAt;
    bool fading = false;
};

/// Whether a loaded tile with the layer's data stands in for `id`: a parent up to 4 levels up, or any child.
/// `loaded` holds the loaded tiles that have the layer's data.
bool isStoodInFor(const OverscaledTileID& id, const std::set<OverscaledTileID>& loaded);

} // namespace mln
