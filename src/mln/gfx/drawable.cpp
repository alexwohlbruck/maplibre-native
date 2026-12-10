#include <mln/gfx/drawable.hpp>

#include <mln/gfx/color_mode.hpp>
#include <mln/gfx/cull_face_mode.hpp>
#include <mln/gfx/drawable_impl.hpp>
#include <mln/gfx/index_vector.hpp>
#include <mln/gfx/types.hpp>
#include <mln/renderer/paint_parameters.hpp>
#include <mln/renderer/render_tile.hpp>
#include <mln/renderer/render_pass.hpp>

namespace mln {
namespace gfx {

struct Drawable::Impl {
    gfx::ColorMode colorMode = gfx::ColorMode::disabled();
    gfx::CullFaceMode cullFaceMode = gfx::CullFaceMode::disabled();

    std::shared_ptr<Bucket> bucket;
    PaintPropertyBindersBase* binders = nullptr; // owned by `bucket`

    Immutable<std::vector<RenderTile>> renderTiles = makeMutable<std::vector<RenderTile>>();
    const RenderTile* renderTile = nullptr; // owned by `renderTiles`
};

Drawable::Drawable(std::string name_)
    : name(name_),
      renderPass(mln::RenderPass::Opaque),
      depthType(DepthMaskType::ReadOnly),
      impl(std::make_unique<Impl>()) {}

Drawable::~Drawable() = default;

const gfx::ColorMode& Drawable::getColorMode() const {
    return impl->colorMode;
}

void Drawable::setColorMode(const gfx::ColorMode& value) {
    impl->colorMode = value;
}

gfx::ColorMode Drawable::resolveColorMode() const {
    return enableColor ? impl->colorMode : gfx::ColorMode::disabled();
}

DepthMode Drawable::resolveDepthMode(const PaintParameters& parameters) const {
    auto own = is3D ? parameters.depthModeFor3D()
                    : parameters.depthModeForSublayer(static_cast<uint8_t>(subLayerIndex), depthType);
    if (!depthModeOverride) {
        if (!enableDepth) {
            return DepthMode::disabled();
        }
        if (is3D && depthMaskFor3D) {
            own.mask = *depthMaskFor3D;
        }
        return own;
    }
    const float span = own.range.max - own.range.min;
    return DepthMode{.func = depthModeOverride->func,
                     .mask = depthModeOverride->mask,
                     .range = {own.range.min + depthModeOverride->range.min * span,
                               own.range.min + depthModeOverride->range.max * span}};
}

const gfx::CullFaceMode& Drawable::getCullFaceMode() const {
    return impl->cullFaceMode;
}

void Drawable::setCullFaceMode(const gfx::CullFaceMode& value) {
    impl->cullFaceMode = value;
}

void Drawable::setIndexData(std::vector<std::uint16_t> indexes, std::vector<UniqueDrawSegment> segments) {
    setIndexData(std::make_shared<gfx::IndexVectorBase>(std::move(indexes)), std::move(segments));
}

static const gfx::Texture2DPtr noTexture;

const gfx::Texture2DPtr& Drawable::getTexture(size_t id) const {
    return (id < textures.size()) ? textures[id] : noTexture;
}

void Drawable::setTexture(std::shared_ptr<gfx::Texture2D> texture, size_t id) {
    assert(id < textures.size());
    if (id >= textures.size()) {
        return;
    }
    textures[id] = std::move(texture);
}

PaintPropertyBindersBase* Drawable::getBinders() {
    return impl->binders;
}
const PaintPropertyBindersBase* Drawable::getBinders() const {
    return impl->binders;
}

/// Set the property binders used for property updates
void Drawable::setBinders(std::shared_ptr<Bucket> bucket_, PaintPropertyBindersBase* binders_) {
    impl->bucket = std::move(bucket_);
    impl->binders = binders_;
}

const RenderTile* Drawable::getRenderTile() const {
    return impl->renderTile;
}

const std::shared_ptr<Bucket>& Drawable::getBucket() const {
    return impl->bucket;
}

void Drawable::setRenderTile(Immutable<std::vector<RenderTile>> renderTiles_, const RenderTile* tile_) {
    impl->renderTiles = std::move(renderTiles_);
    impl->renderTile = tile_;
}

void Drawable::clearRenderTile() {
    static const Immutable<std::vector<RenderTile>> empty = makeMutable<std::vector<RenderTile>>();
    impl->renderTiles = empty;
    impl->renderTile = nullptr;
}

} // namespace gfx
} // namespace mln
