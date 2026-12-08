#include <mln/renderer/layer_group.hpp>

#include <mln/gfx/upload_pass.hpp>
#include <mln/renderer/paint_parameters.hpp>

#include <algorithm>
#include <unordered_map>
#include <set>

namespace mln {

LayerGroupBase::LayerGroupBase(int32_t layerIndex_, std::string name_, Type type_, bool renderToTerrain_)
    : type(type_),
      layerIndex(layerIndex_),
      name(std::move(name_)),
      renderToTerrain(renderToTerrain_) {}

void LayerGroupBase::clearStencilIfAsked(PaintParameters& parameters) {
    if (!clearsStencil || !enabled) {
        return;
    }
    bool draws = false;
    visitLayerGroupDrawables(*this, [&](const gfx::Drawable& drawable) {
        draws = draws || (drawable.getEnabled() && drawable.hasRenderPass(parameters.pass));
    });
    if (draws) {
        parameters.clearStencil();
    }
}

TileLayerGroup::TileLayerGroup(int32_t layerIndex_,
                               std::size_t initialCapacity,
                               std::string name_,
                               bool renderToTerrain_)
    : LayerGroupBase(layerIndex_, std::move(name_), LayerGroupBase::Type::TileLayerGroup, renderToTerrain_) {
    drawablesByTile.reserve(initialCapacity);
    sortedDrawables.reserve(initialCapacity);
}

TileLayerGroup::~TileLayerGroup() = default;

std::size_t TileLayerGroup::getDrawableCount() const {
    return drawablesByTile.size();
}

static const gfx::UniqueDrawable no_tile;

std::size_t TileLayerGroup::getDrawableCount(mln::RenderPass pass, const OverscaledTileID& id) const {
    assert(drawablesByTile.size() == sortedDrawables.size());
    const auto range = drawablesByTile.equal_range({.renderPass = pass, .tileID = id});
    return std::distance(range.first, range.second);
}

std::vector<gfx::UniqueDrawable> TileLayerGroup::removeDrawables(mln::RenderPass pass, const OverscaledTileID& id) {
    assert(drawablesByTile.size() == sortedDrawables.size());
    const auto range = drawablesByTile.equal_range({.renderPass = pass, .tileID = id});
    if (range.first == range.second) {
        return {};
    }
    std::vector<gfx::UniqueDrawable> result(std::distance(range.first, range.second));
    std::size_t idx = 0;
    for (auto it = range.first; it != range.second; ++it) {
        if (it->second->getIs3D() && num3DDrawables > 0) {
            --num3DDrawables;
        }
        result[idx++] = std::move(it->second);
    }
    drawablesByTile.erase(range.first, range.second);
    rebuildSorted();
    return result;
}

void TileLayerGroup::addDrawable(mln::RenderPass pass, const OverscaledTileID& id, gfx::UniqueDrawable&& drawable) {
    assert(drawablesByTile.size() == sortedDrawables.size());
    if (drawable) {
        LayerGroupBase::addDrawable(drawable);
        if (drawable->getIs3D()) {
            ++num3DDrawables;
        }
        sortedDrawables.push_back(drawable.get());
        sortedDirty = true;
        drawablesByTile.insert(
            std::make_pair(TileLayerGroupTileKey{.renderPass = pass, .tileID = id}, std::move(drawable)));
    }
}

std::size_t TileLayerGroup::clearDrawables() {
    const auto count = drawablesByTile.size();
    assert(count == sortedDrawables.size());
    sortedDrawables.clear();
    sortedDirty = false;
    num3DDrawables = 0;
    drawablesByTile.clear();
    return count;
}

void TileLayerGroup::setStencilTiles(RenderTiles tiles) {
    stencilTiles = std::move(tiles);
}

} // namespace mln
