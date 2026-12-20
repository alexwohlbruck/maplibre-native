#pragma once

#include <mln/gfx/renderable.hpp>
#include <mln/gl/renderer_backend.hpp>
#include "android_renderer_backend.hpp"

#include <mln/platform/gl_functions.hpp>

#include <optional>

namespace mln {
namespace android {

class AndroidGLRendererBackend : public AndroidRendererBackend,
                                 public gl::RendererBackend,
                                 public mln::gfx::Renderable {
public:
    AndroidGLRendererBackend();
    ~AndroidGLRendererBackend() override;

    mln::gfx::RendererBackend& getImpl() override { return *this; }

    void updateViewPort() override;

    // Ensures the current context is not cleaned up when destroyed
    void markContextLost() override;

    void resizeFramebuffer(int width, int height) override;
    PremultipliedImage readFramebuffer() override;
    void setAntialiasingSampleCount(int samples) override { antialiasingSampleCount = samples; }

    /// The framebuffer the map draws into: the window's, or a multisampled one when MSAA was asked for and the
    /// window's config has none (the Android emulator offers no multisampled window configs).
    gl::FramebufferID screenFramebuffer();
    /// Resolves the multisampled framebuffer, if any, into the window's.
    void resolveScreen();

    // mln::gfx::RendererBackend implementation
public:
    mln::gfx::Renderable& getDefaultRenderable() override { return *this; }

protected:
    void activate() override {
        // no-op
    }
    void deactivate() override {
        // no-op
    }

    // mln::gl::RendererBackend implementation
protected:
    mln::gl::ProcAddress getExtensionFunctionPointer(const char*) override;
    void updateAssumedState() override;

private:
    void releaseMultisample();

    int antialiasingSampleCount = 0;
    std::optional<bool> windowMultisampled;
    platform::GLuint multisampleFramebuffer = 0;
    platform::GLuint multisampleColor = 0;
    platform::GLuint multisampleDepth = 0;
    Size multisampleSize;
    bool contextLost = false;
};

} // namespace android
} // namespace mln
