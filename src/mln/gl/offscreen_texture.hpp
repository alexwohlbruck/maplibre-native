#pragma once

#include <mln/gfx/offscreen_texture.hpp>
#include <mln/gfx/types.hpp>

namespace mln {
namespace gl {

class Context;

class OffscreenTexture final : public gfx::OffscreenTexture {
public:
    OffscreenTexture(gl::Context&,
                     Size size,
                     gfx::TextureChannelDataType type = gfx::TextureChannelDataType::UnsignedByte,
                     bool depth = true,
                     bool stencil = false);

    bool isRenderable() override;

    PremultipliedImage readStillImage() override;
    const gfx::Texture2DPtr& getTexture() override;
    void setMipmapped(bool mipmapped, uint8_t maxAnisotropy) override;
};

/// A depth-only framebuffer over a depth texture sampled with a comparison: a shadow map.
class ShadowMapTexture final : public gfx::OffscreenTexture {
public:
    ShadowMapTexture(gl::Context&, Size size);

    bool isRenderable() override;

    PremultipliedImage readStillImage() override { return {}; }
    const gfx::Texture2DPtr& getTexture() override;
};

} // namespace gl
} // namespace mln
