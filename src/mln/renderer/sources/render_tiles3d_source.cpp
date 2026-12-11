#include <mln/renderer/sources/render_tiles3d_source.hpp>

namespace mln {

namespace {

class Tiles3DRenderItem final : public RenderItem {
public:
    explicit Tiles3DRenderItem(std::string name_)
        : name(std::move(name_)) {}
    void upload(gfx::UploadPass&) const override {}
    void render(PaintParameters&) const override {}
    bool hasRenderPass(RenderPass) const override { return false; }
    const std::string& getName() const override { return name; }
    void updateDebugDrawables(DebugLayerGroupMap&, PaintParameters&) const override {}

private:
    std::string name;
};

} // namespace

RenderTiles3DSource::RenderTiles3DSource(Immutable<style::Tiles3DSource::Impl> impl_)
    : RenderSource(std::move(impl_)) {}

const style::Tiles3DSource::Impl& RenderTiles3DSource::impl() const {
    return static_cast<const style::Tiles3DSource::Impl&>(*baseImpl);
}

void RenderTiles3DSource::update(Immutable<style::Source::Impl> impl_,
                                 const std::vector<Immutable<style::LayerProperties>>&,
                                 bool needsRendering,
                                 bool,
                                 const TileParameters&) {
    enabled = needsRendering;
    baseImpl = std::move(impl_);
}

std::unique_ptr<RenderItem> RenderTiles3DSource::createRenderItem() {
    return std::make_unique<Tiles3DRenderItem>(baseImpl->id);
}

} // namespace mln
