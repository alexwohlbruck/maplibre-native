#pragma once

#include <mln/gfx/draw_mode.hpp>
#include <mln/gfx/depth_mode.hpp>
#include <mln/gfx/stencil_mode.hpp>
#include <mln/gfx/color_mode.hpp>
#include <mln/gfx/texture2d.hpp>
#include <mln/gfx/context.hpp>
#include <mln/gfx/globe_clip_mask.hpp>
#include <mln/mtl/buffer_resource.hpp>
#include <mln/mtl/mtl_fwd.hpp>
#include <mln/mtl/uniform_buffer.hpp>
#include <mln/shaders/layer_ubo.hpp>
#include <mln/util/noncopyable.hpp>
#include <mln/util/containers.hpp>

#include <array>
#include <atomic>
#include <chrono>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <tuple>
#include <vector>

namespace mln {

class ProgramParameters;
class RenderStaticData;

namespace gfx {
class VertexAttributeArray;
using VertexAttributeArrayPtr = std::shared_ptr<VertexAttributeArray>;
} // namespace gfx

namespace shaders {
struct ClipUBO;
} // namespace shaders

namespace mtl {

class RenderPass;
class RendererBackend;
class ShaderProgram;
class VertexBufferResource;

using UniqueShaderProgram = std::unique_ptr<ShaderProgram>;
using UniqueVertexBufferResource = std::unique_ptr<VertexBufferResource>;
using UniqueUniformBufferArray = std::unique_ptr<gfx::UniformBufferArray>;

class Context final : public gfx::Context {
public:
    Context(RendererBackend&);
    ~Context() noexcept override;
    Context(const Context&) = delete;
    Context& operator=(const Context& other) = delete;

    const RendererBackend& getBackend() const { return backend; }

    void beginFrame() override;
    void endFrame() override;

    uint64_t currentFrameSerial() const noexcept { return frameSerial; }
    uint64_t completedFrameSerial() const noexcept { return completedSerial; }
    /// Attach a completion handler to `buffer` once per frame so retired buffers can be reused once it completes.
    void trackCommandBuffer(MTL::CommandBuffer& buffer);
    /// Shared per-frame command buffer for all offscreen render & mipmap passes (committed once before main pass / endFrame).
    MTLCommandBufferPtr getOrCreateOffscreenCommandBuffer();
    const MTL::CommandBuffer* peekOffscreenCommandBuffer() const noexcept { return offscreenCommandBuffer.get(); }
    void commitOffscreenCommandBuffer();
    /// Acquire a retired `MTL::Buffer` of exact `size` and `usage` whose last-bound frame has completed on the GPU.
    MTLBufferPtr acquireReusableBuffer(NS::UInteger size, MTL::ResourceOptions usage);
    /// Return a still-in-flight `MTL::Buffer` to the retirement pool until `lastUsedFrame` completes on the GPU.
    void retireBuffer(MTLBufferPtr&& buffer, NS::UInteger size, MTL::ResourceOptions usage, uint64_t lastUsedFrame);

    void beginGpuPass(gfx::GpuPass) override;
    void endGpuPass() override;
    /// Times the render pass about to be encoded with `descriptor` on `buffer`: stage-boundary timestamps at the
    /// start of its vertex work and the end of its fragment work. Returns the timer, or -1 for none.
    int beginGpuTimer(MTLRenderPassDescriptorPtr& descriptor, MTL::CommandBuffer& buffer);
    void endGpuTimer(int timer);

    std::unique_ptr<gfx::CommandEncoder> createCommandEncoder() override;

    /// Create a new buffer object
    /// @param data The raw data to copy, may be `nullptr`
    /// @param size The size of the buffer
    /// @param usage Not currently used
    /// @param isIndexBuffer True if the buffer will be used for indexes.  The Metal API only accepts `MTLBuffer`
    /// objects for drawing indexed primitives, so this constrains how the buffer can be managed.
    /// @param persistent Performance hint, assume this buffer will be reused many times.
    BufferResource createBuffer(
        const void* data, std::size_t size, gfx::BufferUsageType usage, bool isIndexBuffer, bool persistent) const;

    UniqueShaderProgram createProgram(shaders::BuiltIn shaderID,
                                      std::string name,
                                      std::string_view source,
                                      std::string_view vertexName,
                                      std::string_view fragmentName,
                                      const ProgramParameters& programParameters,
                                      const mln::unordered_map<std::string, std::string>& additionalDefines);

    MTLTexturePtr createMetalTexture(MTLTextureDescriptorPtr textureDescriptor) const;
    MTLSamplerStatePtr createMetalSamplerState(MTLSamplerDescriptorPtr samplerDescriptor) const;

    /// Called at the end of a frame.
    void performCleanup() override;

    void reduceMemoryUsage() override {}

    gfx::UniqueDrawableBuilder createDrawableBuilder(std::string name) override;
    gfx::UniformBufferPtr createUniformBuffer(const void* data,
                                              std::size_t size,
                                              bool persistent = false,
                                              bool ssbo = false) override;

    UniqueUniformBufferArray createLayerUniformBufferArray() override;

    gfx::ShaderProgramBasePtr getGenericShader(gfx::ShaderRegistry&,
                                               const std::string& name,
                                               gfx::ProjectionVariant) override;

    TileLayerGroupPtr createTileLayerGroup(int32_t layerIndex,
                                           std::size_t initialCapacity,
                                           std::string name,
                                           bool renderToTerrain) override;

    LayerGroupPtr createLayerGroup(int32_t layerIndex,
                                   std::size_t initialCapacity,
                                   std::string name,
                                   bool renderToTerrain) override;

    gfx::Texture2DPtr createTexture2D() override;

    /// A 1x1 texture for a sampler slot a shader declares but a drawable leaves empty, such as the
    /// terrain DEM and depth samplers with terrain off (Drawable::bindTextures). Metal's API
    /// validation aborts on a missing binding; Vulkan and WebGPU bind a dummy the same way.
    const gfx::Texture2DPtr& getDummyTexture();

    gfx::DynamicTexturePtr createDynamicTexture(Size size, gfx::TexturePixelType pixelType) override;

    RenderTargetPtr createRenderTarget(const Size size, const gfx::TextureChannelDataType type, bool stencil) override;

    void resetState(gfx::DepthMode depthMode, gfx::ColorMode colorMode) override;

    void setDirtyState() override;

    void releaseGlobeClipMasks() override;

    std::unique_ptr<gfx::OffscreenTexture> createOffscreenTexture(Size,
                                                                  gfx::TextureChannelDataType,
                                                                  bool,
                                                                  bool) override;

    std::unique_ptr<gfx::OffscreenTexture> createOffscreenTexture(Size, gfx::TextureChannelDataType) override;
    std::unique_ptr<gfx::OffscreenTexture> createShadowMapTexture(Size) override;

    std::unique_ptr<gfx::RenderbufferResource> createRenderbufferResource(gfx::RenderbufferPixelType,
                                                                          Size size) override;

    std::unique_ptr<gfx::DrawScopeResource> createDrawScopeResource() override;

    gfx::VertexAttributeArrayPtr createVertexAttributeArray() const override;

#if !defined(NDEBUG)
    void visualizeStencilBuffer() override;
    void visualizeDepthBuffer(float depthRangeSize) override;
#endif

    void clearStencilBuffer(int32_t) override;

    /// The depth-stencil state clip masks are drawn with, rebuilt when the renderable changes.
    const MTLDepthStencilStatePtr& clipMaskDepthStencilStateFor(const gfx::Renderable&, NS::UInteger sampleCount);
    /// A pipeline state for a clip-mask shader over the position-only tile vertex layout.
    MTLRenderPipelineStatePtr makeClipMaskPipelineState(const ShaderProgram&, const gfx::Renderable&);
    /// The uniform buffer for one clip-mask pass: `persistent` on the first use in a frame, `temp` after that.
    std::optional<BufferResource>& clipMaskUniformBuffer(std::optional<BufferResource>& persistent,
                                                         bool& used,
                                                         std::optional<BufferResource>& temp,
                                                         const void* data,
                                                         std::size_t size);

    MTLDepthStencilStatePtr makeDepthStencilState(const gfx::DepthMode&,
                                                  const gfx::StencilMode&,
                                                  const gfx::Renderable&) const;

    bool emplaceOrUpdateUniformBuffer(gfx::UniformBufferPtr&,
                                      const void* data,
                                      std::size_t size,
                                      bool persistent) override;

    /// Get a reusable buffer containing the standard fixed tile vertices (+/- `util::EXTENT`)
    const BufferResource& getTileVertexBuffer();

    /// Get a reusable buffer containing the standard fixed tile indexes
    const BufferResource& getTileIndexBuffer();

    /// Get a buffer to be bound to unused vertex buffers
    const UniqueVertexBufferResource& getEmptyVertexBuffer();

    bool renderGlobeTileClippingMasks(gfx::RenderPass& renderPass,
                                      RenderStaticData& staticData,
                                      const std::vector<gfx::GlobeClipMask>& masks);

    bool renderTileClippingMasks(gfx::RenderPass& renderPass,
                                 RenderStaticData& staticData,
                                 const std::vector<shaders::ClipUBO>& tileUBOs);

    /// Get the global uniform buffers
    const gfx::UniformBufferArray& getGlobalUniformBuffers() const override { return globalUniformBuffers; };

    /// Get the mutable global uniform buffer array
    gfx::UniformBufferArray& mutableGlobalUniformBuffers() override { return globalUniformBuffers; };

    /// Bind the global uniform buffers
    void bindGlobalUniformBuffers(gfx::RenderPass&) const noexcept override;

    /// Unbind the global uniform buffers
    void unbindGlobalUniformBuffers(gfx::RenderPass&) const noexcept override {}

private:
    RendererBackend& backend;
    bool cleanupOnDestruction = true;

    std::optional<BufferResource> emptyBuffer;
    std::optional<BufferResource> tileVertexBuffer;
    std::optional<BufferResource> tileIndexBuffer;

    UniqueVertexBufferResource emptyVertexBuffer;

    gfx::Texture2DPtr dummyTexture;

    gfx::ShaderProgramBasePtr clipMaskShader;
    MTLDepthStencilStatePtr clipMaskDepthStencilState;
    MTLRenderPipelineStatePtr clipMaskPipelineState;
    std::optional<BufferResource> clipMaskUniformsBuffer;
    bool clipMaskUniformsBufferUsed = false;

    struct GlobeClipMesh {
        BufferResource vertices;
        BufferResource indices;
        std::size_t indexCount;
    };
    gfx::ShaderProgramBasePtr globeClipMaskShader;
    MTLRenderPipelineStatePtr globeClipMaskPipelineState;
    std::optional<BufferResource> globeClipMaskUniformsBuffer;
    bool globeClipMaskUniformsBufferUsed = false;
    std::map<std::tuple<uint8_t, bool, bool, bool>, GlobeClipMesh> globeClipMeshes;
    const gfx::Renderable* stencilStateRenderable = nullptr;
    NS::UInteger stencilStateSampleCount = 0;

    UniformBufferArray globalUniformBuffers;

    /// A frame's render pass timestamps, read once the GPU has finished every command buffer they were taken in.
    /// Opaque and translucent layers share one render pass, which Apple GPUs time only as a whole: it counts as
    /// translucent, the pass begun last while it was open.
    struct GpuTimerFrame {
        NS::SharedPtr<MTL::CounterSampleBuffer> samples;
        std::vector<gfx::GpuPass> passes;
        std::vector<const MTL::CommandBuffer*> buffers;
        std::shared_ptr<std::atomic<int>> pending = std::make_shared<std::atomic<int>>(0);
        /// Still in the GPU's hands when its turn came again: this frame goes untimed
        bool busy = false;
    };
    static constexpr std::size_t gpuTimersPerFrame = 32;
    std::optional<bool> gpuTimersSupported;
    std::array<GpuTimerFrame, 3> gpuTimerFrames;
    std::size_t gpuTimerFrame = 0;
    std::optional<gfx::GpuPass> openGpuPass;
    std::vector<int> openGpuTimers;
    /// A GPU timestamp and the steady clock at one moment, to turn the GPU's ticks into time
    std::optional<std::pair<uint64_t, std::chrono::steady_clock::time_point>> gpuClockOrigin;
    double gpuTickNanoseconds = 0;
    bool supportsGpuTimers();
    void readGpuTimers();

    struct FrameFence {
        uint64_t serial = 0;
        std::atomic<int> pending{0};
    };
    struct RetiredBuffer {
        MTLBufferPtr buffer;
        NS::UInteger size = 0;
        MTL::ResourceOptions usage = 0;
        uint64_t lastUsedFrame = 0;
        uint64_t retiredAtFrame = 0;
    };
    uint64_t frameSerial = 1;
    uint64_t completedSerial = 0;
    std::shared_ptr<FrameFence> activeFence;
    std::vector<const MTL::CommandBuffer*> activeFrameBuffers;
    MTLCommandBufferPtr offscreenCommandBuffer;
    std::deque<std::shared_ptr<FrameFence>> inFlightFences;
    std::vector<RetiredBuffer> retiredBuffers;
    std::size_t retiredBytes = 0;
    void advanceCompletedFrames();
    void pruneRetiredBuffers();
};

} // namespace mtl
} // namespace mln
