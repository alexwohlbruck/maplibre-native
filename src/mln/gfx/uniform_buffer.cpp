#include <mln/gfx/uniform_buffer.hpp>

#include <mln/gfx/context.hpp>

namespace mln {
namespace gfx {

std::shared_ptr<UniformBuffer> UniformBufferArray::nullref = nullptr;

UniformBufferArray::UniformBufferArray(UniformBufferArray&& other)
    : uniformBufferVector(std::move(other.uniformBufferVector)),
      populatedMask(other.populatedMask) {
    other.populatedMask = 0;
}

UniformBufferArray& UniformBufferArray::operator=(UniformBufferArray&& other) {
    uniformBufferVector = std::move(other.uniformBufferVector);
    populatedMask = other.populatedMask;
    other.populatedMask = 0;
    return *this;
}

UniformBufferArray& UniformBufferArray::operator=(const UniformBufferArray& other) {
    if (this == &other) {
        return *this;
    }
    for (size_t id = 0; id < other.uniformBufferVector.size(); id++) {
        uniformBufferVector[id] = other.uniformBufferVector[id];
    }
    populatedMask = other.populatedMask;
    return *this;
}

const std::shared_ptr<UniformBuffer>& UniformBufferArray::get(const size_t id) const {
    return (id < uniformBufferVector.size()) ? uniformBufferVector[id] : nullref;
}

const std::shared_ptr<UniformBuffer>& UniformBufferArray::set(const size_t id,
                                                              std::shared_ptr<UniformBuffer> uniformBuffer) {
    assert(id < uniformBufferVector.size());
    if (id >= uniformBufferVector.size()) {
        return nullref;
    }
    static_assert(shaders::maxUBOCountPerShader <= 64);
    if (uniformBuffer) {
        populatedMask |= (std::uint64_t{1} << id);
    } else {
        populatedMask &= ~(std::uint64_t{1} << id);
    }
    uniformBufferVector[id] = std::move(uniformBuffer);
    return uniformBufferVector[id];
}

void UniformBufferArray::createOrUpdate(const size_t id,
                                        const std::vector<uint8_t>& data,
                                        gfx::Context& context,
                                        bool persistent) {
    createOrUpdate(id, data.data(), data.size(), context, persistent);
}

void UniformBufferArray::createOrUpdate(
    const size_t id, const void* data, const std::size_t size, gfx::Context& context, bool persistent) {
    if (auto& ubo = get(id); ubo && ubo->getSize() == size) {
        ubo->update(data, size);
    } else {
        set(id, context.createUniformBuffer(data, size, persistent));
    }
}

} // namespace gfx
} // namespace mln
