#include <mln/mtl/buffer_resource.hpp>

#include <mln/mtl/context.hpp>
#include <mln/mtl/renderer_backend.hpp>

#include <Metal/MTLDevice.hpp>
#include <Metal/MTLRenderCommandEncoder.hpp>

#include <algorithm>
#include <atomic>
#include <cstring>

namespace mln {
namespace mtl {

namespace {
// The `setVertexBytes:length:atIndex:` method is the best option for binding a very small
// amount (less than 4 KB) of dynamic buffer data to a vertex function, as shown in Listing
// 5-1. This method avoids the overhead of creating an intermediary MTLBuffer object.
// https://developer.apple.com/library/archive/documentation/3DDrawing/Conceptual/MTLBestPracticesGuide/BufferBindings.html
constexpr auto bufferThreshold = 4096;
std::atomic<std::uint64_t> nextBufferUniqueId{1};
} // namespace

BufferResource::BufferResource(Context& context_,
                               const void* data,
                               std::size_t size_,
                               MTL::ResourceOptions usage_,
                               bool isIndexBuffer_,
                               bool persistent_)
    : context(context_),
      size(static_cast<NS::UInteger>(size_)),
      usage(usage_),
      uniqueId(nextBufferUniqueId.fetch_add(1, std::memory_order_relaxed)),
      isIndexBuffer(isIndexBuffer_),
      persistent(persistent_) {
    // If the buffer is small, not for indexes, and not explicitly persistent, skip the overhead of an `NSBuffer`
    if (size_ < bufferThreshold && !isIndexBuffer_ && !persistent) {
        if (data) {
            raw.assign(static_cast<const std::uint8_t*>(data), static_cast<const std::uint8_t*>(data) + size);
        } else {
            raw.resize(size);
        }
        assert(raw.size() == size);
    } else {
        if (usage == MTL::ResourceStorageModeShared && size > 0) {
            buffer = context.acquireReusableBuffer(size, usage);
            if (buffer && data) {
                std::memcpy(buffer->contents(), data, size);
            }
        }
        if (!buffer) {
            auto& device = context.getBackend().getDevice();
            buffer = NS::TransferPtr((data && size) ? device->newBuffer(data, size, usage)
                                                    : device->newBuffer(size, usage));
        }

        if (!buffer) {
            throw std::bad_alloc();
        }
    }

    if (isValid()) {
        auto& stats = context.renderingStats();
        stats.numBuffers++;
        stats.memBuffers += size;
        stats.totalBuffers++;
        if (buffer) {
            stats.totalBufferObjs++;
        }
    }
}

BufferResource::BufferResource(BufferResource&& other) noexcept
    : context(other.context),
      buffer(std::move(other.buffer)),
      raw(std::move(other.raw)),
      size(other.size),
      usage(other.usage),
      uniqueId(other.uniqueId),
      lastBoundFrame(other.lastBoundFrame),
      version(other.version),
      isIndexBuffer(other.isIndexBuffer),
      persistent(other.persistent),
      usingVertexBuffer(other.usingVertexBuffer) {
    other.lastBoundFrame = 0;
}

BufferResource::~BufferResource() noexcept {
    if (isValid()) {
        context.renderingStats().numBuffers--;
        context.renderingStats().memBuffers -= size;
    }
}

BufferResource BufferResource::clone() const {
    return {context, contents(), size, usage, isIndexBuffer, persistent};
}

BufferResource& BufferResource::operator=(BufferResource&& other) noexcept {
    assert(&context == &other.context);
    if (isValid()) {
        context.renderingStats().numBuffers--;
        context.renderingStats().memBuffers -= size;
    }

    buffer = std::move(other.buffer);
    raw = std::move(other.raw);
    size = other.size;
    usage = other.usage;
    uniqueId = other.uniqueId;
    lastBoundFrame = other.lastBoundFrame;
    other.lastBoundFrame = 0;
    version = other.version;
    isIndexBuffer = other.isIndexBuffer;
    persistent = other.persistent;
    usingVertexBuffer = other.usingVertexBuffer;
    return *this;
}

const MTLBufferPtr& BufferResource::getMetalBuffer() const noexcept {
    if (buffer) {
        lastBoundFrame = context.currentFrameSerial();
    }
    return buffer;
}

void BufferResource::update(const void* newData, std::size_t updateSize, std::size_t offset) {
    assert(size >= 0 && updateSize + offset <= size);
    updateSize = std::min(updateSize, size - offset);
    if (updateSize <= 0) {
        return;
    }

    auto& stats = context.renderingStats();
    if (buffer) {
        const bool updateIsEntireBuffer = (offset == 0 && updateSize == size);

        // If the entire buffer is being updated, make sure it's changed
        if (updateIsEntireBuffer) {
            if (memcmp(buffer->contents(), newData, updateSize) == 0) {
                return;
            }
        }

        if (usage == MTL::ResourceStorageModeShared) {
            // Safe to overwrite in place once the GPU has finished every frame that bound this buffer.
            if (lastBoundFrame <= context.completedFrameSerial()) {
                std::memcpy(static_cast<std::uint8_t*>(buffer->contents()) + offset, newData, updateSize);
                stats.bufferUpdateBytes += updateSize;
                stats.bufferUpdates++;
                version++;
                return;
            }

            // Still potentially in flight on the GPU: swap to a completed buffer from the retirement pool if available.
            auto newBuffer = context.acquireReusableBuffer(size, usage);
            bool allocated = false;
            if (newBuffer) {
                auto* const dst = static_cast<std::uint8_t*>(newBuffer->contents());
                if (updateIsEntireBuffer) {
                    std::memcpy(dst, newData, size);
                } else {
                    std::memcpy(dst, buffer->contents(), size);
                    std::memcpy(dst + offset, newData, updateSize);
                }
            } else {
                auto& device = context.getBackend().getDevice();
                if (updateIsEntireBuffer) {
                    newBuffer = NS::TransferPtr(device->newBuffer(newData, size, usage));
                } else {
                    newBuffer = NS::TransferPtr(device->newBuffer(size, usage));
                    if (newBuffer) {
                        auto* const dst = static_cast<std::uint8_t*>(newBuffer->contents());
                        std::memcpy(dst, buffer->contents(), size);
                        std::memcpy(dst + offset, newData, updateSize);
                    }
                }
                if (!newBuffer) {
                    throw std::bad_alloc();
                }
                allocated = true;
            }

            context.retireBuffer(std::move(buffer), size, usage, lastBoundFrame);
            buffer = std::move(newBuffer);
            lastBoundFrame = 0;
            if (allocated) {
                stats.totalBuffers++;
                stats.totalBufferObjs++;
            }
            stats.bufferObjUpdates++;
            stats.bufferUpdateBytes += updateSize;
            stats.bufferUpdates++;
            version++;
            return;
        }

        const uint8_t* newBufferSource = nullptr;
        std::unique_ptr<uint8_t[]> tempBuffer;
        auto& device = context.getBackend().getDevice();
        if (updateIsEntireBuffer) {
            newBufferSource = static_cast<const uint8_t*>(newData);
        } else {
            if (auto* const oldContent = static_cast<uint8_t*>(buffer->contents())) {
                tempBuffer.reset(new (std::nothrow) uint8_t[size]);
                assert(tempBuffer);
                if (tempBuffer) {
                    memcpy(tempBuffer.get(), oldContent, size);
                    memcpy(tempBuffer.get() + offset, newData, updateSize);
                    newBufferSource = tempBuffer.get();
                }
            }
        }

        if (newBufferSource) {
            auto newBuffer = NS::TransferPtr(device->newBuffer(newBufferSource, size, usage));
            if (!newBuffer) {
                throw std::bad_alloc();
            }
            buffer = std::move(newBuffer);
            lastBoundFrame = 0;
            stats.totalBuffers++;
            stats.totalBufferObjs++;
            stats.bufferObjUpdates++;
            stats.bufferUpdateBytes += updateSize;
        }
    } else if (raw.size() > 0) {
        std::memcpy(raw.data() + offset, newData, updateSize);
        stats.bufferUpdateBytes += updateSize;
    }
    stats.bufferUpdates++;
    version++;
}

bool BufferResource::needReBind(VersionType version_) const noexcept {
    // If we're using a raw buffer, an update means we have to re-bind.
    // For a MTLBuffer, the binding can be left alone.
    return (version != version_);
}

void BufferResource::bindVertex(const MTLRenderCommandEncoderPtr& encoder,
                                const std::size_t offset,
                                const std::size_t index,
                                std::size_t size_) const noexcept {
    assert(offset + size_ <= size);
    if (const auto* mtlBuf = buffer.get()) {
        lastBoundFrame = context.currentFrameSerial();
        encoder->setVertexBuffer(mtlBuf, static_cast<NS::UInteger>(offset), static_cast<NS::UInteger>(index));
        usingVertexBuffer = true;
    } else if (!raw.empty()) {
        size_ = size_ ? std::min(size_, size - offset) : size - offset;
        encoder->setVertexBytes(raw.data() + offset, size_, index);
        usingVertexBuffer = false;
    }
}

void BufferResource::bindFragment(const MTLRenderCommandEncoderPtr& encoder,
                                  const std::size_t offset,
                                  const std::size_t index,
                                  std::size_t size_) const noexcept {
    assert(offset + size_ <= size);
    if (const auto* mtlBuf = buffer.get()) {
        lastBoundFrame = context.currentFrameSerial();
        encoder->setFragmentBuffer(mtlBuf, static_cast<NS::UInteger>(offset), static_cast<NS::UInteger>(index));
    } else if (!raw.empty()) {
        size_ = size_ ? std::min(size_, size - offset) : size - offset;
        encoder->setFragmentBytes(raw.data() + offset, size_, index);
    }
}

void BufferResource::updateVertexBindOffset(const MTLRenderCommandEncoderPtr& encoder,
                                            std::size_t offset,
                                            std::size_t index,
                                            std::size_t size_) const noexcept {
    // If we're using a MTLBuffer, just update the offset.
    // The documentation for `setVertexBufferOffset` indicates that it should work for buffers
    // assigned using `setVertexBytes` but, in practice, it produces a validation failure:
    // `Set Vertex Buffer Offset Validation index(1) must have an existing buffer.`
    if (buffer.get() && usingVertexBuffer) {
        lastBoundFrame = context.currentFrameSerial();
        encoder->setVertexBufferOffset(offset, index);
    } else {
        bindVertex(encoder, offset, index, size_);
    }
}

void BufferResource::updateFragmentBindOffset(const MTLRenderCommandEncoderPtr& encoder,
                                              std::size_t offset,
                                              std::size_t index,
                                              std::size_t size_) const noexcept {
    if (buffer.get()) {
        lastBoundFrame = context.currentFrameSerial();
        encoder->setFragmentBufferOffset(offset, index);
    } else {
        bindFragment(encoder, offset, index, size_);
    }
}

} // namespace mtl
} // namespace mln
