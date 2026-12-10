#include <mln/gl/drawable_gl.hpp>
#include <mln/gl/drawable_gl_impl.hpp>
#include <mln/gl/texture2d.hpp>
#include <mln/gl/texture_2d_array.hpp>
#include <mln/gl/upload_pass.hpp>
#include <mln/gl/vertex_array.hpp>
#include <mln/gl/vertex_attribute_gl.hpp>
#include <mln/gl/vertex_buffer_resource.hpp>
#include <mln/shaders/segment.hpp>
#include <mln/shaders/gl/shader_program_gl.hpp>
#include <mln/util/instrumentation.hpp>
#include <mln/util/logging.hpp>
#include <mln/util/string.hpp>
#include <limits>

#if defined(MLN_VALIDATE_UNIFORM_BLOCK_BINDINGS)
#include <unordered_set>
#endif

#include <atomic>

namespace mln {
namespace gl {

DrawableGL::DrawableGL(std::string name_)
    : Drawable(std::move(name_)),
      impl(std::make_unique<Impl>()) {}

DrawableGL::~DrawableGL() {
    impl->attributeBuffers.clear();
}

void DrawableGL::draw(PaintParameters& parameters) const {
    MLN_TRACE_FUNC();

    if (isCustom) {
        return;
    }

    auto& context = static_cast<gl::Context&>(parameters.context);

    if (shader) {
        const auto& shaderGL = static_cast<const ShaderProgramGL&>(*shader);
        if (!shaderGL.isReady(context)) {
            return;
        }
        // Upload skipped this drawable earlier in the frame while the shader was still linking.
        if (impl->indexes && !impl->segments.empty() && !attributeUpdateTime) {
            context.markProgramPending();
            return;
        }
        if (shaderGL.getGLProgramID() != context.program.getCurrentValue()) {
            context.program = shaderGL.getGLProgramID();
        }
    }
    if (!shader || context.program.getCurrentValue() == 0) {
        mln::Log::Warning(Event::General, "Missing shader for drawable " + util::toString(getID()) + "/" + getName());
        assert(false);
        return;
    }

    context.setDepthMode(resolveDepthMode(parameters));

    // force disable depth test for debugging
    // context.setDepthMode({gfx::DepthFunctionType::Always, gfx::DepthMaskType::ReadOnly, {0,1}});

    if (stencilWriteRef) {
        context.setStencilMode(gfx::StencilMode{.test = gfx::StencilMode::Always{},
                                                .ref = *stencilWriteRef,
                                                .mask = 0b11111111,
                                                .fail = gfx::StencilOpType::Keep,
                                                .depthFail = gfx::StencilOpType::Keep,
                                                .pass = gfx::StencilOpType::Replace});
    } else if (stencilModeOverride) {
        context.setStencilMode(*stencilModeOverride);
    } else if (!is3D) {
        // For 3D mode, stenciling is handled by the layer group
        context.setStencilMode(makeStencilMode(parameters));
    }

    context.setColorMode(resolveColorMode());
    context.setCullFaceMode(getCullFaceMode());

    context.setScissorTest(parameters.scissorRect);

    impl->uniformBuffers.bind();
    bindTextures();

#if defined(MLN_VALIDATE_UNIFORM_BLOCK_BINDINGS)
    // A draw call issued while any of the shader's uniform blocks has no buffer bound
    // at its binding point is rejected by validating drivers ("DrawElements:
    // ValidateState() failed" on the Android emulator), silently dropping geometry.
    // Name the offender, once per drawable/block pair. glGetIntegeri_v is a host
    // round-trip per block per draw on the emulator, so this is opt-in.
    {
        const auto& shaderGLDebug = static_cast<const ShaderProgramGL&>(*shader);
        for (const auto& block : shaderGLDebug.getUniformBlocks()) {
            platform::GLint bound = 0;
            MBGL_CHECK_ERROR(platform::glGetIntegeri_v(
                GL_UNIFORM_BUFFER_BINDING, static_cast<platform::GLuint>(block.binding), &bound));
            if (bound == 0) {
                static std::unordered_set<std::string> reported;
                if (reported.emplace(getName() + "/" + std::string(block.name)).second) {
                    mln::Log::Warning(Event::GraphicsBackend,
                                      "Drawable '" + getName() + "' drawn with no buffer bound for uniform block '" +
                                          std::string(block.name) + "' (binding " + util::toString(block.binding) +
                                          ")");
                }
            }
        }
    }
#endif

    // One instance per instance-attribute entry (mirrors the Metal backend); no
    // instance attributes means a single, ordinary draw (drawInstanced falls back).
    // getMinCount() returns SIZE_MAX for an empty array, so guard against that.
    const auto& instanceAttrs = getInstanceAttributes();
    std::size_t instanceCount = instanceAttrs ? instanceAttrs->getMinCount() : 1;
    if (instanceCount == std::numeric_limits<std::size_t>::max()) {
        instanceCount = 1;
    }

    if (depthBias) {
        MBGL_CHECK_ERROR(glEnable(GL_POLYGON_OFFSET_FILL));
        MBGL_CHECK_ERROR(glPolygonOffset(depthBias->slope, depthBias->constant));
    }
    for (const auto& seg : impl->segments) {
        const auto& glSeg = static_cast<DrawSegmentGL&>(*seg);
        const auto& mlSeg = glSeg.getSegment();
        if (mlSeg.indexLength > 0 && glSeg.getVertexArray().isValid()) {
            context.bindVertexArray = glSeg.getVertexArray().getID();
            context.drawInstanced(glSeg.getMode(), mlSeg.indexOffset, mlSeg.indexLength, instanceCount);
        }
    }
    if (depthBias) {
        MBGL_CHECK_ERROR(glPolygonOffset(0, 0));
        MBGL_CHECK_ERROR(glDisable(GL_POLYGON_OFFSET_FILL));
    }
    // Callers (TileLayerGroupGL::render, LayerGroupGL::render, renderTileClippingMasks)
    // unbind the VAO once after their draw loop rather than paying glBindVertexArray(0) per draw.
}

void DrawableGL::setIndexData(gfx::IndexVectorBasePtr indexes, std::vector<UniqueDrawSegment> segments) {
    impl->indexes = std::move(indexes);
    impl->segments = std::move(segments);
    impl->uploadedIndexSerial = 0;
}

void DrawableGL::updateVertexAttributes(gfx::VertexAttributeArrayPtr vertices,
                                        std::size_t vertexCount,
                                        gfx::DrawMode mode,
                                        gfx::IndexVectorBasePtr indexes,
                                        const SegmentBase* segments,
                                        std::size_t segmentCount) {
    gfx::Drawable::setVertexAttributes(std::move(vertices));
    impl->vertexCount = vertexCount;

    std::vector<std::unique_ptr<Drawable::DrawSegment>> drawSegs;
    drawSegs.reserve(segmentCount);
    for (std::size_t i = 0; i < segmentCount; ++i) {
        // A vertex array is kept and bound again in upload: making one is a driver round trip
        VertexArray vertexArray{{nullptr, false}};
        if (i < impl->segments.size()) {
            vertexArray = std::move(static_cast<DrawSegmentGL&>(*impl->segments[i]).getVertexArray());
        }
        const auto& seg = segments[i];
        auto segCopy = SegmentBase{
            // no copy constructor
            seg.vertexOffset,
            seg.indexOffset,
            seg.vertexLength,
            seg.indexLength,
            seg.baseInstance,
            seg.instanceCount,
            seg.sortKey,
        };
        auto drawSeg = std::make_unique<DrawableGL::DrawSegmentGL>(mode, std::move(segCopy), std::move(vertexArray));
        drawSegs.push_back(std::move(drawSeg));
    }

    impl->indexes = std::move(indexes);
    impl->segments = std::move(drawSegs);
    impl->uploadedIndexSerial = 0;
}

void DrawableGL::setVertices(std::vector<uint8_t>&& data, std::size_t count, gfx::AttributeDataType type_) {
    impl->vertexData = std::move(data);
    impl->vertexCount = count;
    impl->vertexType = type_;
}

const gfx::UniformBufferArray& DrawableGL::getUniformBuffers() const {
    return impl->uniformBuffers;
}

gfx::UniformBufferArray& DrawableGL::mutableUniformBuffers() {
    return impl->uniformBuffers;
}

void DrawableGL::setVertexAttrId(const size_t id) {
    impl->vertexAttrId = id;
}

struct IndexBufferGL : public gfx::IndexBufferBase {
    IndexBufferGL(std::unique_ptr<gfx::IndexBuffer>&& buffer_)
        : buffer(std::move(buffer_)) {}
    ~IndexBufferGL() override = default;

    std::unique_ptr<mln::gfx::IndexBuffer> buffer;

    // Tells this buffer apart from one it replaced, whose GL name it may reuse.
    const std::uint64_t serial = nextSerial++;

private:
    static inline std::atomic<std::uint64_t> nextSerial{1};
};

void DrawableGL::upload(gfx::UploadPass& uploadPass) {
    if (isCustom) {
        return;
    }
    if (!shader) {
        Log::Warning(Event::General, "Missing shader for drawable " + util::toString(getID()) + "/" + getName());
        assert(false);
        return;
    }

    MLN_TRACE_FUNC();
#ifdef MLN_TRACY_ENABLE
    {
        auto str = name + "/" + (tileID ? util::toString(*tileID) : std::string());
        MLN_ZONE_STR(str);
    }
#endif

    auto& context = uploadPass.getContext();
    auto& glContext = static_cast<gl::Context&>(context);
    if (!static_cast<const ShaderProgramGL&>(*shader).isReady(glContext)) {
        return;
    }
    constexpr auto usage = gfx::BufferUsageType::StaticDraw;

    // Create an index buffer if necessary}
    if (impl->indexes && (!impl->indexes->getBuffer() || impl->indexes->getDirty())) {
        MLN_TRACE_ZONE(build indexes);
        auto indexBufferResource{
            uploadPass.createIndexBufferResource(impl->indexes->data(), impl->indexes->bytes(), usage)};
        auto indexBuffer = std::make_unique<gfx::IndexBuffer>(impl->indexes->elements(),
                                                              std::move(indexBufferResource));
        auto buffer = std::make_unique<IndexBufferGL>(std::move(indexBuffer));
        impl->indexes->setBuffer(std::move(buffer));
        impl->indexes->setDirty(false);
    }

    // Build the vertex attributes and bindings, if necessary
    const auto& instanceAttrs = getInstanceAttributes();
    bool bindingsRebuilt = false;
    bool vaoBindingsChanged = false;
    if (impl->attributeBindings.empty() ||
        (vertexAttributes && (!attributeUpdateTime || vertexAttributes->isModifiedAfter(*attributeUpdateTime))) ||
        (instanceAttrs && (!attributeUpdateTime || instanceAttrs->isModifiedAfter(*attributeUpdateTime)))) {
        MLN_TRACE_ZONE(build attributes);
        bindingsRebuilt = true;
        auto prevBindings = std::move(impl->attributeBindings);
        auto prevBuffers = std::move(impl->attributeBuffers);

        // Apply drawable values to shader defaults
        const auto& defaults = shader->getVertexAttributes();
        const auto& overrides = *vertexAttributes;

        const auto& indexAttribute = defaults.get(impl->vertexAttrId);
        const auto vertexAttributeIndex = static_cast<std::size_t>(indexAttribute ? indexAttribute->getIndex() : -1);

        std::vector<std::unique_ptr<gfx::VertexBufferResource>> vertexBuffers;
        impl->attributeBindings = uploadPass.buildAttributeBindings(impl->vertexCount,
                                                                    impl->vertexType,
                                                                    vertexAttributeIndex,
                                                                    impl->vertexData,
                                                                    defaults,
                                                                    overrides,
                                                                    usage,
                                                                    attributeUpdateTime,
                                                                    vertexBuffers);

        impl->attributeBuffers = std::move(vertexBuffers);

        // Build per-instance attribute bindings and merge them into the same binding
        // array (mirrors the Metal backend). Instance attributes use shader attribute
        // locations distinct from the per-vertex ones, so they slot in by index; each
        // gets divisor 1 so it advances once per instance rather than per vertex.
        if (instanceAttrs) {
            std::vector<std::unique_ptr<gfx::VertexBufferResource>> instanceBuffers;
            auto instanceBindings = uploadPass.buildAttributeBindings(instanceAttrs->getMinCount(),
                                                                      gfx::AttributeDataType::Byte,
                                                                      static_cast<std::size_t>(-1),
                                                                      /*vertexData=*/{},
                                                                      shader->getInstanceAttributes(),
                                                                      *instanceAttrs,
                                                                      gfx::BufferUsageType::StreamDraw,
                                                                      attributeUpdateTime,
                                                                      instanceBuffers);
            for (std::size_t i = 0; i < instanceBindings.size(); ++i) {
                if (instanceBindings[i]) {
                    instanceBindings[i]->divisor = 1;
                    if (impl->attributeBindings.size() <= i) {
                        impl->attributeBindings.resize(i + 1);
                    }
                    impl->attributeBindings[i] = instanceBindings[i];
                }
            }
            for (auto& b : instanceBuffers) {
                impl->attributeBuffers.push_back(std::move(b));
            }
        }

        // Skip re-binding the VAO when dynamic updates only refilled the same GL buffer objects in place.
        vaoBindingsChanged = prevBindings.size() != impl->attributeBindings.size() || !prevBuffers.empty() ||
                             !impl->attributeBuffers.empty();
        for (std::size_t i = 0; !vaoBindingsChanged && i < prevBindings.size(); ++i) {
            const auto& a = prevBindings[i];
            const auto& b = impl->attributeBindings[i];
            if (a.has_value() != b.has_value()) {
                vaoBindingsChanged = true;
            } else if (a && (a->vertexBufferResource != b->vertexBufferResource ||
                             a->attribute.dataType != b->attribute.dataType ||
                             a->attribute.offset != b->attribute.offset || a->vertexStride != b->vertexStride ||
                             a->divisor != b->divisor)) {
                vaoBindingsChanged = true;
            }
        }
    }

    // Bind a VAO for each segment when bindings or the index buffer changed.
    if (impl->indexes) {
        const auto& indexBuffer = static_cast<IndexBufferGL&>(*impl->indexes->getBuffer());
        if (vaoBindingsChanged || impl->uploadedIndexSerial != indexBuffer.serial) {
            bool allBound = true;
            for (const auto& seg : impl->segments) {
                MLN_TRACE_ZONE(segment);
                auto& glSeg = static_cast<DrawSegmentGL&>(*seg);
                const auto& mlSeg = glSeg.getSegment();

                if (mlSeg.indexLength == 0) {
                    continue;
                }

                for (auto& binding : impl->attributeBindings) {
                    // Per-instance bindings (divisor != 0) are indexed by instance, not by the
                    // segment's vertex offset, so leave their offset untouched.
                    if (binding && binding->divisor == 0) {
                        binding->vertexOffset = static_cast<uint32_t>(mlSeg.vertexOffset);
                    }
                }

                if (!glSeg.getVertexArray().isValid()) {
                    auto vertexArray = glContext.createVertexArray();
                    vertexArray.bind(glContext, *indexBuffer.buffer, impl->attributeBindings);
                    assert(vertexArray.isValid());
                    if (vertexArray.isValid()) {
                        glSeg.setVertexArray(std::move(vertexArray));
                        glSeg.setIndexBufferSerial(indexBuffer.serial);
                    } else {
                        allBound = false;
                    }
                } else if (vaoBindingsChanged || glSeg.getIndexBufferSerial() != indexBuffer.serial) {
                    glSeg.getVertexArray().bind(glContext, *indexBuffer.buffer, impl->attributeBindings);
                    glSeg.setIndexBufferSerial(indexBuffer.serial);
                }
            }
            impl->uploadedIndexSerial = allBound ? indexBuffer.serial : 0;
        }
    }

    for (const auto& texture : textures) {
        if (texture && texture->needsUpload()) {
            texture->upload();
        }
    }

    if (bindingsRebuilt || !attributeUpdateTime) {
        attributeUpdateTime = util::MonotonicTimer::now();
    }
}

gfx::StencilMode DrawableGL::makeStencilMode(PaintParameters& parameters) const {
    if (enableStencil && parameters.stencilClippingAvailable) {
        if (!is3D && tileID) {
            return parameters.stencilModeForClipping(tileID->toUnwrapped());
        }
        assert(false);
    }
    return gfx::StencilMode::disabled();
}

void DrawableGL::uploadTextures() const {
    MLN_TRACE_FUNC();
    for (const auto& texture : textures) {
        if (texture) {
            texture->upload();
        }
    }
}

void DrawableGL::bindTextures() const {
    // Each sampler takes the unit of its texture id, where ShaderProgramGL::reflectProgram points it at link time.
    for (size_t id = 0; id < textures.size(); id++) {
        if (const auto& texture = textures[id]) {
            if (shader->getSamplerLocation(id)) {
                static_cast<gl::Texture2D&>(*texture).bindToUnit(static_cast<int32_t>(id));
            }
        }
    }
    // Extra sampler2DArray (instanced terrain depth DEM), bound with the program active here.
    if (arrayTexture && arrayTextureSlot >= 0) {
        if (shader->getSamplerLocation(static_cast<size_t>(arrayTextureSlot))) {
            arrayTexture->bindToUnit(arrayTextureSlot);
        }
    }
}

void DrawableGL::unbindTextures() const {
    for (const auto& texture : textures) {
        if (texture) {
            static_cast<gl::Texture2D&>(*texture).unbind();
        }
    }
}

} // namespace gl
} // namespace mln
