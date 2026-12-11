#pragma once

#include <mln/renderer/render_source.hpp>
#include <mln/renderer/render_tree.hpp>
#include <mln/style/sources/tiles3d_source_impl.hpp>

namespace mln {

/// A `3d-tiles` source in the renderer: no tile pyramid, only the root URL its `mesh-3d` layers load from.
class RenderTiles3DSource final : public RenderSource {
public:
    explicit RenderTiles3DSource(Immutable<style::Tiles3DSource::Impl>);

    const style::Tiles3DSource::Impl& impl() const;

    bool isLoaded() const final { return true; }
    void update(Immutable<style::Source::Impl>,
                const std::vector<Immutable<style::LayerProperties>>&,
                bool needsRendering,
                bool needsRelayout,
                const TileParameters&) final;
    std::unique_ptr<RenderItem> createRenderItem() final;
    void prepare(const SourcePrepareParameters&) final {}
    void updateFadingTiles() final {}
    bool hasFadingTiles() const final { return false; }
    std::unordered_map<std::string, std::vector<Feature>> queryRenderedFeatures(
        const ScreenLineString&,
        const TransformState&,
        const std::unordered_map<std::string, const RenderLayer*>&,
        const RenderedQueryOptions&,
        const GlobalStateMap*,
        const mat4&) const final {
        return {};
    }
    std::vector<Feature> querySourceFeatures(const SourceQueryOptions&, const GlobalStateMap*) const final { return {}; }
    void reduceMemoryUse() final {}
    void dumpDebugLogs() const final {}
};

} // namespace mln
