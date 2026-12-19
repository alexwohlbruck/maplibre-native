#include <mln/mtl/render_pass.hpp>

#include <mln/mtl/command_encoder.hpp>
#include <mln/mtl/renderable_resource.hpp>
#include <mln/mtl/context.hpp>
#include <mln/util/logging.hpp>

#include <Metal/Metal.hpp>

namespace mln {
namespace mtl {

RenderPass::RenderPass(CommandEncoder& commandEncoder_, const char* name, const gfx::RenderPassDescriptor& descriptor)
    : descriptor(descriptor),
      commandEncoder(commandEncoder_) {
    auto& resource = descriptor.renderable.getResource<RenderableResource>();

    resource.bind();

    if (const auto& cmdBuff = resource.getCommandBuffer()) {
        // When switching from batched offscreen passes to the screen's command buffer, commit
        // the shared offscreen buffer first so its textures are scheduled before the main pass.
        if (cmdBuff.get() != commandEncoder.context.peekOffscreenCommandBuffer()) {
            commandEncoder.context.commitOffscreenCommandBuffer();
        }
        commandBuffer = cmdBuff;
        if (auto rpd = resource.getRenderPassDescriptor()) {
            if (descriptor.clearColor || descriptor.clearDepth || descriptor.clearStencil) {
                if (auto copy = NS::TransferPtr(rpd->copy())) {
                    if (auto* colorTarget = copy->colorAttachments()->object(0); colorTarget && descriptor.clearColor) {
                        const auto& c = *descriptor.clearColor;
                        colorTarget->setLoadAction(MTL::LoadActionClear);
                        colorTarget->setClearColor(MTL::ClearColor::Make(c.r, c.g, c.b, c.a));
                    }
                    if (auto* depthTarget = copy->depthAttachment();
                        depthTarget && depthTarget->texture() && descriptor.clearDepth) {
                        depthTarget->setLoadAction(MTL::LoadActionClear);
                        depthTarget->setClearDepth(*descriptor.clearDepth);
                    }
                    if (auto* stencilTarget = copy->stencilAttachment();
                        stencilTarget && stencilTarget->texture() && descriptor.clearStencil) {
                        stencilTarget->setLoadAction(MTL::LoadActionClear);
                        stencilTarget->setClearStencil(static_cast<uint32_t>(*descriptor.clearStencil));
                    }
                    rpd = std::move(copy);
                }
            }
            commandEncoder.context.trackCommandBuffer(*cmdBuff.get());
            gpuTimer = commandEncoder.context.beginGpuTimer(rpd, *cmdBuff.get());
            encoder = NS::RetainPtr(cmdBuff->renderCommandEncoder(rpd.get()));

            const auto& texture = rpd->colorAttachments()->object(0)->texture();
            width = texture->width();
            height = texture->height();
            sampleCount = texture->sampleCount();
            currentScissorRect = wholeTarget();
        }
    }

    assert(encoder);

    // Push the groups already accumulated by the encoder
    commandEncoder.visitDebugGroups([this](const auto& group) {
        debugGroups.emplace_back(gfx::DebugGroup<gfx::RenderPass>{*this, group.c_str()});
    });

    // Push the group for the name provided
    debugGroups.emplace_back(gfx::DebugGroup<gfx::RenderPass>{*this, name});

    // Let the encoder pass along any groups pushed to it after this
    commandEncoder.trackRenderPass(this);

    commandEncoder.context.performCleanup();
}

RenderPass::~RenderPass() {
    commandEncoder.forgetRenderPass(this);
    endEncoding();
}

void RenderPass::endEncoding() {
    debugGroups.clear();

    if (encoder) {
        encoder->endEncoding();
        encoder.reset();
    }
    if (gpuTimer >= 0) {
        commandEncoder.context.endGpuTimer(gpuTimer);
        gpuTimer = -1;
    }

    resetState();
}

void RenderPass::resetState() {
    currentPipelineState.reset();
    currentDepthStencilState.reset();
    currentStencilReferenceValue = 0;
    for (int i = 0; i < maxBinds; ++i) {
        vertexBinds[i].reset();
        fragmentBinds[i].reset();
        fragmentTextureBindings[i].reset();
        fragmentSamplerStates[i].reset();
        vertexTextureBindings[i].reset();
        vertexSamplerStates[i].reset();
    }

    currentCullMode = MTL::CullModeNone;
    currentWinding = MTL::WindingClockwise;
    currentScissorRect = wholeTarget();
    currentDepthRange.reset();
}

namespace {
constexpr auto missing = "<none>";
NS::String* toNSString(const char* str) {
    return NS::String::string(str ? str : missing, NS::UTF8StringEncoding);
}
} // namespace

void RenderPass::pushDebugGroup(const char* theName) {
    assert(encoder);
    if (encoder) {
        encoder->pushDebugGroup(toNSString(theName));
    }
}

void RenderPass::popDebugGroup() {
    assert(encoder);
    if (encoder) {
        encoder->popDebugGroup();
    }
}

void RenderPass::addDebugSignpost(const char* theName) {
    assert(encoder);
    if (encoder) {
        encoder->insertDebugSignpost(toNSString(theName));
    }
}

void RenderPass::bindVertex(const BufferResource& buf, std::size_t offset, std::size_t index, std::size_t size) {
    const auto actualSize = size ? size : buf.getSizeInBytes() - offset;
    assert(actualSize <= buf.getSizeInBytes());
    assert(0 <= index && index < maxBinds);
    if (0 <= index && index < maxBinds) {
        const auto bufId = buf.getUniqueId();
        if (auto& bind = vertexBinds[index]) {
            // Is this the same buffer already bound to this index?
            if (bind->bufId == bufId && !buf.needReBind(bind->version) && bind->size == actualSize) {
                // Yes, but is the offset different?
                if (bind->offset != offset) {
                    // Yes, update just the offset
                    buf.updateVertexBindOffset(encoder, offset, index, actualSize);
                    bind->offset = offset;
                }
                return;
            }
        }
        vertexBinds[index] = BindInfo{.bufId = bufId, .size = actualSize, .offset = offset, .version = buf.getVersion()};
    }
    buf.bindVertex(encoder, offset, index, actualSize);
}

void RenderPass::unbindVertex(std::size_t index) {
    vertexBinds[index] = std::nullopt;
}

void RenderPass::bindFragment(const BufferResource& buf, std::size_t offset, std::size_t index, std::size_t size) {
    const auto actualSize = size ? size : buf.getSizeInBytes() - offset;
    assert(actualSize <= buf.getSizeInBytes());
    assert(0 <= index && index < maxBinds);
    if (0 <= index && index < maxBinds) {
        const auto bufId = buf.getUniqueId();
        if (auto& bind = fragmentBinds[index]) {
            // Is this the same buffer already bound to this index?
            if (bind->bufId == bufId && !buf.needReBind(bind->version) && bind->size == actualSize) {
                // Yes, but is the offset different?
                if (bind->offset != offset) {
                    // Yes, update just the offset
                    buf.updateFragmentBindOffset(encoder, offset, index, actualSize);
                    bind->offset = offset;
                }
                return;
            }
        }
        fragmentBinds[index] = BindInfo{.bufId = bufId, .size = actualSize, .offset = offset, .version = buf.getVersion()};
    }
    buf.bindFragment(encoder, offset, index, actualSize);
}

void RenderPass::unbindFragment(std::size_t index) {
    fragmentBinds[index] = std::nullopt;
}

void RenderPass::setDepthStencilState(const MTLDepthStencilStatePtr& state) {
    if (state != currentDepthStencilState) {
        currentDepthStencilState = state;
        encoder->setDepthStencilState(currentDepthStencilState.get());
    }
}

void RenderPass::setStencilReference(int32_t referenceValue) {
    if (referenceValue != currentStencilReferenceValue) {
        currentStencilReferenceValue = referenceValue;
        encoder->setStencilReferenceValue(currentStencilReferenceValue);
    }
}

void RenderPass::setFragmentTexture(const MTLTexturePtr& texture, int32_t location) {
    assert(0 <= location && location < maxBinds);
    if (0 <= location && location < maxBinds) {
        if (fragmentTextureBindings[location] != texture) {
            fragmentTextureBindings[location] = texture;
            encoder->setFragmentTexture(texture.get(), location);
        }
    }
}

void RenderPass::setFragmentSamplerState(const MTLSamplerStatePtr& state, int32_t location) {
    assert(0 <= location && location < maxBinds);
    if (0 <= location && location < maxBinds) {
        if (fragmentSamplerStates[location] != state) {
            fragmentSamplerStates[location] = state;
            encoder->setFragmentSamplerState(state.get(), location);
        }
    }
}

void RenderPass::setVertexTexture(const MTLTexturePtr& texture, int32_t location) {
    assert(0 <= location && location < maxBinds);
    if (0 <= location && location < maxBinds) {
        if (vertexTextureBindings[location] != texture) {
            vertexTextureBindings[location] = texture;
            encoder->setVertexTexture(texture.get(), location);
        }
    }
}

void RenderPass::setVertexSamplerState(const MTLSamplerStatePtr& state, int32_t location) {
    assert(0 <= location && location < maxBinds);
    if (0 <= location && location < maxBinds) {
        if (vertexSamplerStates[location] != state) {
            vertexSamplerStates[location] = state;
            encoder->setVertexSamplerState(state.get(), location);
        }
    }
}

/// Set the render pipeline state
void RenderPass::setRenderPipelineState(const MTLRenderPipelineStatePtr& pipelineState) {
    if (pipelineState != currentPipelineState) {
        currentPipelineState = pipelineState;
        encoder->setRenderPipelineState(currentPipelineState.get());
    }
}

void RenderPass::setCullMode(const MTL::CullMode mode) {
    if (mode != currentCullMode) {
        encoder->setCullMode(mode);
        currentCullMode = mode;
    }
}

void RenderPass::setFrontFacingWinding(const MTL::Winding winding) {
    if (winding != currentWinding) {
        encoder->setFrontFacingWinding(winding);
        currentWinding = winding;
    }
}

MTL::ScissorRect RenderPass::wholeTarget() const {
    return {.x = 0, .y = 0, .width = width, .height = height};
}

void RenderPass::setScissorRect(MTL::ScissorRect rect) {
    // An empty rect turns scissoring off, as on OpenGL
    if (rect.width == 0 && rect.height == 0 && rect.x == 0 && rect.y == 0) {
        rect = wholeTarget();
    }
    if (rect.x != currentScissorRect.x || rect.y != currentScissorRect.y || rect.width != currentScissorRect.width ||
        rect.height != currentScissorRect.height) {
        if (rect.width + rect.x > width) {
            rect.width = width - rect.x;
        }
        if (rect.height + rect.y > height) {
            rect.height = height - rect.y;
        }
        encoder->setScissorRect(rect);
        currentScissorRect = rect;
    }
}

void RenderPass::setDepthRange(const Range<float>& range) {
    if (range != currentDepthRange) {
        encoder->setViewport({.originX = 0.0,
                              .originY = 0.0,
                              .width = static_cast<double>(width),
                              .height = static_cast<double>(height),
                              .znear = range.min,
                              .zfar = range.max});
        currentDepthRange = range;
    }
}

} // namespace mtl
} // namespace mln
