#include <mln/renderer/tile_fades.hpp>

#include <mln/renderer/render_layer.hpp>
#include <mln/renderer/render_tile.hpp>
#include <mln/style/layer_impl.hpp>

#include <algorithm>

namespace mln {

namespace {
constexpr int parentDepth = 4;
constexpr Duration forgetAfter = std::chrono::milliseconds(3000);
} // namespace

void TileFades::update(const RenderTiles& tiles,
                       const style::Layer::Impl& layer,
                       const LayerPrepareParameters& params) {
    const double milliseconds = layer.metadata.tileFadeDuration;
    if (milliseconds <= 0 || params.mode != MapMode::Continuous || params.terrain || !tiles || !params.source) {
        fades.clear();
        fading = false;
        return;
    }
    beginFrame(params.timePoint);
    const auto duration = std::chrono::duration_cast<Duration>(std::chrono::duration<double, std::milli>(milliseconds));
    std::optional<std::set<OverscaledTileID>> loaded;
    for (const RenderTile& tile : *tiles) {
        if (!tile.getBucket(layer)) continue;
        factor(tile.getOverscaledTileID(), duration, [&] {
            if (!loaded) loaded = params.source->getLoadedTilesWithBucket(layer);
            return isStoodInFor(tile.getOverscaledTileID(), *loaded);
        });
    }
}

void TileFades::beginFrame(TimePoint now_) {
    now = now_;
    fading = false;
    if (now - prunedAt < forgetAfter) return;
    prunedAt = now;
    std::erase_if(fades, [&](const auto& entry) { return now - entry.second.seen > forgetAfter; });
}

float TileFades::factor(const OverscaledTileID& id, Duration duration, const std::function<bool()>& standsIn) {
    auto it = fades.find(id);
    if (it == fades.end()) {
        it = fades.emplace(id, Fade{.start = now, .seen = now, .settled = standsIn(), .factor = 0.0f}).first;
    }
    Fade& fade = it->second;
    fade.seen = now;
    const double t = fade.settled || duration <= Duration::zero()
                         ? 1.0
                         : std::chrono::duration<double>(now - fade.start) / std::chrono::duration<double>(duration);
    if (t >= 1.0) {
        fade.factor = 1.0f;
    } else {
        fading = true;
        fade.factor = static_cast<float>(t * t * (3.0 - 2.0 * t));
    }
    return fade.factor;
}

float TileFades::lastFactor(const OverscaledTileID& id) const {
    const auto it = fades.find(id);
    return it != fades.end() && it->second.seen == now ? it->second.factor : 1.0f;
}

bool isStoodInFor(const OverscaledTileID& id, const std::set<OverscaledTileID>& loaded) {
    const int lowest = std::max(0, static_cast<int>(id.overscaledZ) - parentDepth);
    for (int z = id.overscaledZ - 1; z >= lowest; --z) {
        if (loaded.contains(id.scaledTo(static_cast<uint8_t>(z)))) return true;
    }
    return std::ranges::any_of(loaded, [&](const OverscaledTileID& other) { return other.isChildOf(id); });
}

} // namespace mln
