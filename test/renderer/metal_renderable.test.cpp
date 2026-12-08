#if MLN_RENDER_BACKEND_METAL
#include <mln/test/util.hpp>

#include <mln/gfx/backend_scope.hpp>
#include <mln/gfx/headless_backend.hpp>
#include <mln/gfx/offscreen_texture.hpp>
#include <mln/mtl/context.hpp>
#include <mln/mtl/renderable_resource.hpp>
#include <mln/mtl/renderer_backend.hpp>

#include <Metal/Metal.hpp>

#include <chrono>
#include <thread>

using namespace mln;

// Each frame an upload pass and then a render pass bind the headless renderable, and only the
// swap after the render pass commits. If the second bind replaces the pending command buffer, one
// buffer per frame is never committed, and after about 64 frames (the queue's default pool) the
// next commandBuffer() call blocks forever.
TEST(MetalRenderable, BindKeepsThePendingCommandBuffer) {
    auto backend = gfx::HeadlessBackend::Create({256, 256});
    gfx::BackendScope scope{*backend->getRendererBackend()};
    auto& resource = backend->getRendererBackend()->getDefaultRenderable().getResource<mtl::RenderableResource>();

    resource.bind();
    const MTL::CommandBuffer* pending = resource.getCommandBuffer().get();
    ASSERT_NE(pending, nullptr);

    resource.bind();
    EXPECT_EQ(resource.getCommandBuffer().get(), pending);

    resource.swap();
    resource.bind();
    EXPECT_NE(resource.getCommandBuffer().get(), nullptr);
    resource.swap();
}

// Only the color of an offscreen target outlives its pass. Where the GPU can render depth and
// stencil without memory behind them, the target holds the color texture alone.
TEST(MetalRenderable, OffscreenDepthAndStencilTakeNoMemory) {
    auto backend = gfx::HeadlessBackend::Create({256, 256});
    gfx::BackendScope scope{*backend->getRendererBackend()};
    auto& context = static_cast<mtl::Context&>(backend->getRendererBackend()->getContext());
    if (!context.getBackend().isMemorylessTextureSupported()) {
        GTEST_SKIP() << "This GPU has no memoryless textures";
    }

    const auto before = context.renderingStats().memTextures;
    const auto target = context.createOffscreenTexture(
        {512, 512}, gfx::TextureChannelDataType::UnsignedByte, /*depth=*/true, /*stencil=*/true);
    auto& resource = target->getResource<mtl::RenderableResource>();
    resource.bind();
    EXPECT_EQ(context.renderingStats().memTextures - before, 512 * 512 * 4);
    resource.swap();
}

// An offscreen pass must be committed without waiting for the GPU. Hold the queue on an event that only
// the CPU signals, a second after the pass is committed: if swap waited, it would come back after that
// second. Reading the image back still has to wait for the pass and return what it drew.
TEST(MetalRenderable, AnOffscreenPassDoesNotWaitForTheGPU) {
    auto backend = gfx::HeadlessBackend::Create({64, 64});
    gfx::BackendScope scope{*backend->getRendererBackend()};
    auto& rendererBackend = static_cast<mtl::RendererBackend&>(*backend->getRendererBackend());
    auto offscreen = rendererBackend.getContext<mtl::Context>().createOffscreenTexture(
        {64, 64}, gfx::TextureChannelDataType::UnsignedByte, false, false);
    auto& resource = offscreen->getResource<mtl::RenderableResource>();

    const auto event = NS::TransferPtr(rendererBackend.getDevice()->newSharedEvent());
    const auto blocker = rendererBackend.getCommandQueue()->commandBuffer();
    blocker->encodeWait(event.get(), 1);
    blocker->commit();
    std::thread release([&] {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        event->setSignaledValue(1);
    });

    resource.bind();
    const auto colorTarget = resource.getRenderPassDescriptor()->colorAttachments()->object(0);
    colorTarget->setLoadAction(MTL::LoadActionClear);
    colorTarget->setStoreAction(MTL::StoreActionStore);
    colorTarget->setClearColor(MTL::ClearColor::Make(1.0, 0.0, 0.0, 1.0));
    resource.getCommandBuffer()->renderCommandEncoder(resource.getRenderPassDescriptor().get())->endEncoding();

    const auto start = std::chrono::steady_clock::now();
    resource.swap();
    const auto swapTime = std::chrono::steady_clock::now() - start;
    EXPECT_LT(swapTime, std::chrono::milliseconds(500));

    const PremultipliedImage image = offscreen->readStillImage();
    release.join();
    ASSERT_TRUE(image.valid());
    EXPECT_EQ(255, image.data[0]);
    EXPECT_EQ(0, image.data[1]);
    EXPECT_EQ(0, image.data[2]);
    EXPECT_EQ(255, image.data[3]);
}

// Updating a >4 KB buffer while its command buffer is still in flight leaves the bound buffer intact and swaps to a
// fresh or recycled MTLBuffer; once the GPU completes those frames, subsequent updates reuse buffers without allocating.
TEST(MetalRenderable, BufferResourceReusesBuffersAfterGPUCompletion) {
    auto backend = gfx::HeadlessBackend::Create({64, 64});
    gfx::BackendScope scope{*backend->getRendererBackend()};
    auto& rendererBackend = static_cast<mtl::RendererBackend&>(*backend->getRendererBackend());
    auto& context = rendererBackend.getContext<mtl::Context>();

    constexpr std::size_t size = 8192;
    std::vector<uint8_t> dataA(size, 1);
    std::vector<uint8_t> dataB(size, 2);
    std::vector<uint8_t> dataC(size, 3);

    auto buf = context.createBuffer(dataA.data(), size, gfx::BufferUsageType::StreamDraw, false, true);
    MTL::Buffer* firstPtr = buf.getMetalBuffer().get();
    ASSERT_NE(firstPtr, nullptr);

    // Simulate an in-flight command buffer held on a shared event
    const auto event = NS::TransferPtr(rendererBackend.getDevice()->newSharedEvent());
    auto* blocker = rendererBackend.getCommandQueue()->commandBuffer();
    blocker->encodeWait(event.get(), 1);
    context.beginFrame();
    context.trackCommandBuffer(*blocker);
    // Mark buf as bound in the current frame
    EXPECT_EQ(buf.getMetalBuffer().get(), firstPtr);
    blocker->commit();
    context.endFrame();

    // Update while frame 1 is still blocked on the GPU: must NOT overwrite firstPtr
    const auto totalBefore = context.renderingStats().totalBufferObjs;
    buf.update(dataB.data(), size, 0);
    EXPECT_NE(buf.getMetalBuffer().get(), firstPtr);
    EXPECT_EQ(static_cast<const uint8_t*>(firstPtr->contents())[0], 1);
    EXPECT_EQ(static_cast<const uint8_t*>(buf.contents())[0], 2);
    EXPECT_EQ(context.renderingStats().totalBufferObjs, totalBefore + 1);

    // Let frame 1 finish on the GPU, then bind frame 2 and complete it too
    event->setSignaledValue(1);
    blocker->waitUntilCompleted();
    const MTL::Buffer* secondPtr = buf.getMetalBuffer().get();

    context.beginFrame();
    auto* pass2 = rendererBackend.getCommandQueue()->commandBuffer();
    context.trackCommandBuffer(*pass2);
    EXPECT_EQ(buf.getMetalBuffer().get(), secondPtr);
    // While frame 2 is in flight, an update reuses the retired firstPtr with zero new MTLBuffer allocations
    buf.update(dataC.data(), size, 0);
    EXPECT_EQ(buf.getMetalBuffer().get(), firstPtr);
    EXPECT_EQ(context.renderingStats().totalBufferObjs, totalBefore + 1);
    pass2->commit();
    pass2->waitUntilCompleted();
    context.endFrame();

    // Once completed, updating updates in place with zero allocations and same MTLBuffer
    context.beginFrame();
    buf.update(dataA.data(), size, 0);
    EXPECT_EQ(buf.getMetalBuffer().get(), firstPtr);
    EXPECT_EQ(context.renderingStats().totalBufferObjs, totalBefore + 1);
    context.endFrame();
}
#endif
