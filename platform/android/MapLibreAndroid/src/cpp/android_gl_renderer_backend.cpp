#include "android_gl_renderer_backend.hpp"

#include <mln/gfx/backend_scope.hpp>
#include <mln/gl/context.hpp>
#include <mln/gl/renderable_resource.hpp>
#include <mln/gl/defines.hpp>

#include <algorithm>
#include <array>

#include <EGL/egl.h>

#include <cassert>

namespace mln {
namespace android {

class AndroidGLRenderableResource final : public mln::gl::RenderableResource {
public:
    AndroidGLRenderableResource(AndroidGLRendererBackend& backend_)
        : backend(backend_) {}

    void bind() override {
        assert(gfx::BackendScope::exists());
        backend.setFramebufferBinding(backend.screenFramebuffer());
        backend.setViewport(0, 0, backend.getSize());
    }

    void swap() override {
        backend.resolveScreen();
        const auto& swapBehaviour = static_cast<AndroidGLRendererBackend&>(backend).getSwapBehavior();
        if (swapBehaviour == gfx::Renderable::SwapBehaviour::Flush) {
            static_cast<gl::Context&>(backend.getContext()).finish();
        }
    }

private:
    AndroidGLRendererBackend& backend;
};

AndroidGLRendererBackend::AndroidGLRendererBackend()
    : gl::RendererBackend(gfx::ContextMode::Unique),
      mln::gfx::Renderable({64, 64}, std::make_unique<AndroidGLRenderableResource>(*this)) {}

AndroidGLRendererBackend::~AndroidGLRendererBackend() {
    if (!contextLost) {
        releaseMultisample();
    }
}

gl::FramebufferID AndroidGLRendererBackend::screenFramebuffer() {
    using namespace platform;
    if (antialiasingSampleCount < 2) {
        return 0;
    }
    if (!windowMultisampled) {
        setFramebufferBinding(0);
        GLint samples = 0;
        MBGL_CHECK_ERROR(glGetIntegerv(GL_SAMPLES, &samples));
        windowMultisampled = samples > 1;
    }
    if (*windowMultisampled) {
        return 0;
    }
    const Size size = getSize();
    if (multisampleFramebuffer && multisampleSize == size) {
        return multisampleFramebuffer;
    }
    releaseMultisample();
    GLint maxSamples = 0;
    MBGL_CHECK_ERROR(glGetIntegerv(GL_MAX_SAMPLES, &maxSamples));
    const GLsizei samples = std::min<GLint>(antialiasingSampleCount, maxSamples);
    if (samples < 2) {
        return 0;
    }
    GLint previousRenderbuffer = 0;
    MBGL_CHECK_ERROR(glGetIntegerv(GL_RENDERBUFFER_BINDING, &previousRenderbuffer));
    std::array<GLuint, 2> renderbuffers{};
    MBGL_CHECK_ERROR(glGenRenderbuffers(2, renderbuffers.data()));
    multisampleColor = renderbuffers[0];
    multisampleDepth = renderbuffers[1];
    const auto width = static_cast<GLsizei>(size.width);
    const auto height = static_cast<GLsizei>(size.height);
    MBGL_CHECK_ERROR(glBindRenderbuffer(GL_RENDERBUFFER, multisampleColor));
    MBGL_CHECK_ERROR(glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, width, height));
    MBGL_CHECK_ERROR(glBindRenderbuffer(GL_RENDERBUFFER, multisampleDepth));
    MBGL_CHECK_ERROR(glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH24_STENCIL8, width, height));
    MBGL_CHECK_ERROR(glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(previousRenderbuffer)));
    MBGL_CHECK_ERROR(glGenFramebuffers(1, &multisampleFramebuffer));
    setFramebufferBinding(multisampleFramebuffer);
    MBGL_CHECK_ERROR(
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, multisampleColor));
    MBGL_CHECK_ERROR(
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, multisampleDepth));
    multisampleSize = size;
    return multisampleFramebuffer;
}

void AndroidGLRendererBackend::resolveScreen() {
    using namespace platform;
    if (!multisampleFramebuffer) {
        return;
    }
    const auto width = static_cast<GLint>(multisampleSize.width);
    const auto height = static_cast<GLint>(multisampleSize.height);
    MBGL_CHECK_ERROR(glBindFramebuffer(GL_READ_FRAMEBUFFER, multisampleFramebuffer));
    MBGL_CHECK_ERROR(glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0));
    MBGL_CHECK_ERROR(
        glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST));
    const std::array<GLenum, 2> discarded{GL_COLOR_ATTACHMENT0, GL_DEPTH_STENCIL_ATTACHMENT};
    MBGL_CHECK_ERROR(glInvalidateFramebuffer(GL_READ_FRAMEBUFFER, 2, discarded.data()));
    MBGL_CHECK_ERROR(glBindFramebuffer(GL_FRAMEBUFFER, 0));
    assumeFramebufferBinding(0);
}

void AndroidGLRendererBackend::releaseMultisample() {
    using namespace platform;
    if (multisampleFramebuffer) {
        setFramebufferBinding(0);
        MBGL_CHECK_ERROR(glDeleteFramebuffers(1, &multisampleFramebuffer));
        const std::array<GLuint, 2> renderbuffers{multisampleColor, multisampleDepth};
        MBGL_CHECK_ERROR(glDeleteRenderbuffers(2, renderbuffers.data()));
    }
    multisampleFramebuffer = multisampleColor = multisampleDepth = 0;
}

gl::ProcAddress AndroidGLRendererBackend::getExtensionFunctionPointer(const char* name) {
    assert(gfx::BackendScope::exists());
    return eglGetProcAddress(name);
}

void AndroidGLRendererBackend::updateViewPort() {
    assert(gfx::BackendScope::exists());
    setViewport(0, 0, getSize());
}

void AndroidGLRendererBackend::resizeFramebuffer(int width, int height) {
    setRenderableSize({static_cast<uint32_t>(width), static_cast<uint32_t>(height)});
}

PremultipliedImage AndroidGLRendererBackend::readFramebuffer() {
    assert(gfx::BackendScope::exists());
    return gl::RendererBackend::readFramebuffer(getSize());
}

void AndroidGLRendererBackend::updateAssumedState() {
    assumeFramebufferBinding(0);
    assumeViewport(0, 0, getSize());
}

void AndroidGLRendererBackend::markContextLost() {
    contextLost = true;
    multisampleFramebuffer = multisampleColor = multisampleDepth = 0;
    if (context) {
        getContext<gl::Context>().setCleanupOnDestruction(false);
    }
}

} // namespace android
} // namespace mln

namespace mln {
namespace gfx {

template <>
std::unique_ptr<android::AndroidRendererBackend> Backend::Create<mln::gfx::Backend::Type::OpenGL>(ANativeWindow*) {
    return std::make_unique<android::AndroidGLRendererBackend>();
}

} // namespace gfx
} // namespace mln
