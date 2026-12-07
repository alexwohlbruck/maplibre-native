#include <mln/renderer/light_pools.hpp>

#include <mln/gfx/color_mode.hpp>
#include <mln/gfx/context.hpp>
#include <mln/gfx/cull_face_mode.hpp>
#include <mln/gfx/drawable_builder.hpp>
#include <mln/gfx/index_vector.hpp>
#include <mln/gfx/vertex_attribute.hpp>
#include <mln/gfx/vertex_vector.hpp>
#include <mln/shaders/segment.hpp>
#include <mln/shaders/shader_defines.hpp>

#include <algorithm>
#include <cmath>

namespace mln {
namespace light_pools {

namespace {

struct Instance {
    std::array<float, 4> pool;
    std::array<float, 3> color;
};
static_assert(sizeof(Instance) == poolFloats * 4);

/// MapLibre's world size at zoom 0, in pixels
constexpr double worldSize = 512;

const std::vector<uint16_t> cornerIndices{0, 1, 2, 1, 3, 2};

void pack(gfx::VertexVector<Instance>& out, const std::vector<float>& packed) {
    for (std::size_t i = 0; i + poolFloats <= packed.size(); i += poolFloats) {
        const float* p = packed.data() + i;
        out.emplace_back(Instance{.pool = {p[0], p[1], p[2], p[3]}, .color = {p[4], p[5], p[6]}});
    }
}

} // namespace

std::shared_ptr<gfx::VertexVectorBase> instances(const std::vector<float>& packed) {
    auto out = std::make_shared<gfx::VertexVector<Instance>>();
    pack(*out, packed);
    return out;
}

bool refill(gfx::Drawable& drawable, const std::vector<float>& packed) {
    using namespace shaders;
    const auto& attributes = drawable.getInstanceAttributes();
    const auto* attribute = attributes ? attributes->get(idLightPoolPoolInstanceAttribute).get() : nullptr;
    auto vector = attribute ? std::static_pointer_cast<gfx::VertexVector<Instance>>(attribute->getSharedRawData())
                            : nullptr;
    if (!vector || packed.size() < poolFloats) return false;
    const auto drawn = vector->elements();
    vector->clear();
    pack(*vector, packed);
    vector->updateModified();
    if (vector->elements() != drawn) {
        const SegmentBase segment{0, 0, 4, 6, 0, vector->elements()};
        drawable.updateVertexAttributes(drawable.getVertexAttributes(),
                                        4,
                                        gfx::Triangles(),
                                        std::make_shared<gfx::IndexVectorBase>(std::vector<uint16_t>(cornerIndices)),
                                        &segment,
                                        1);
    }
    return true;
}

std::unique_ptr<gfx::Drawable> build(gfx::Context& context,
                                     const gfx::ShaderProgramBasePtr& shader,
                                     const std::string& name,
                                     const std::shared_ptr<gfx::VertexVectorBase>& instances,
                                     bool glow) {
    using namespace shaders;
    if (!shader || !instances || instances->getRawCount() == 0) return nullptr;
    auto corners = std::make_shared<gfx::VertexVector<std::array<float, 2>>>();
    for (const auto& c : {std::array<float, 2>{-1, -1}, {1, -1}, {-1, 1}, {1, 1}}) corners->emplace_back(c);
    const auto indices = std::make_shared<gfx::IndexVectorBase>(std::vector<uint16_t>(cornerIndices));
    auto attributes = context.createVertexAttributeArray();
    if (const auto& attr = attributes->set(idLightPoolCornerVertexAttribute)) {
        attr->setSharedRawData(corners, 0, 0, sizeof(std::array<float, 2>), gfx::AttributeDataType::Float2);
    }
    auto instanceAttributes = context.createVertexAttributeArray();
    if (const auto& attr = instanceAttributes->set(idLightPoolPoolInstanceAttribute)) {
        attr->setSharedRawData(
            instances, offsetof(Instance, pool), 0, sizeof(Instance), gfx::AttributeDataType::Float4);
    }
    if (const auto& attr = instanceAttributes->set(idLightPoolColorInstanceAttribute)) {
        attr->setSharedRawData(
            instances, offsetof(Instance, color), 0, sizeof(Instance), gfx::AttributeDataType::Float3);
    }
    auto builder = context.createDrawableBuilder(name);
    if (!builder) return nullptr;
    builder->setShader(shader);
    builder->setIs3D(glow);
    builder->setRenderPass(RenderPass::Translucent);
    builder->setEnableColor(true);
    builder->setColorMode(gfx::ColorMode::additive());
    builder->setCullFaceMode(gfx::CullFaceMode::disabled());
    builder->setEnableStencil(false);
    builder->setEnableDepth(glow);
    if (glow) builder->setDepthType(gfx::DepthMaskType::ReadOnly);
    builder->setVertexAttributes(std::move(attributes));
    builder->setInstanceAttributes(std::move(instanceAttributes));
    builder->setRawVertices({}, 4, gfx::AttributeDataType::Float2);
    const SegmentBase segment{0, 0, 4, 6, 0, instances->getRawCount()};
    builder->setSegments(gfx::Triangles(), indices, &segment, 1);
    builder->flush(context);
    auto drawables = builder->clearDrawables();
    return drawables.empty() ? nullptr : std::move(drawables.front());
}

shaders::LightPoolUBO uniforms(const std::array<float, 16>& matrix,
                               const std::array<float, 12>& local,
                               float scale,
                               std::array<float, 2> billboard) {
    return {.matrix = matrix, .local = local, .params = {scale, billboard[0], billboard[1], 0}};
}

std::array<float, 2> billboardScale(double zoom, double fov, double width, double height) {
    const double k = worldSize * std::exp2(zoom) / std::tan(fov / 2);
    return {static_cast<float>(k * height / std::max(width, 1.0)), static_cast<float>(k)};
}

double groundShare(double raised) {
    const double t = std::clamp((raised - 1) / 3, 0.0, 1.0);
    return 1 - t * t * (3 - 2 * t);
}

} // namespace light_pools
} // namespace mln
