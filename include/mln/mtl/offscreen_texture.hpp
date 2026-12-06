#pragma once

#include <mln/gfx/offscreen_texture.hpp>
#include <mln/gfx/types.hpp>

namespace mln {
namespace mtl {

class Context;
class Texture2D;

class OffscreenTexture final : public gfx::OffscreenTexture {
public:
    OffscreenTexture(Context&, Size size, gfx::TextureChannelDataType type, bool depth, bool stencil);
    /// A depth target whose depth is kept and sampled with a `LessEqual` comparison (getTexture gives it)
    struct ShadowMap {};
    OffscreenTexture(Context&, Size size, ShadowMap);

    bool isRenderable() override;

    PremultipliedImage readStillImage() override;
    const gfx::Texture2DPtr& getTexture() override;
    void setMipmapped(bool mipmapped, uint8_t maxAnisotropy) override;
};

} // namespace mtl
} // namespace mln
