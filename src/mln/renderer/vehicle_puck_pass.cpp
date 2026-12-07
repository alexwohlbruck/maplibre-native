#include <mln/renderer/vehicle_puck_pass.hpp>

#include <mln/gfx/color_mode.hpp>
#include <mln/gfx/context.hpp>
#include <mln/gfx/cull_face_mode.hpp>
#include <mln/gfx/depth_mode.hpp>
#include <mln/gfx/drawable.hpp>
#include <mln/gfx/drawable_builder.hpp>
#include <mln/gfx/index_vector.hpp>
#include <mln/gfx/projection_variant.hpp>
#include <mln/gfx/shader_registry.hpp>
#include <mln/gfx/uniform_buffer.hpp>
#include <mln/gfx/upload_pass.hpp>
#include <mln/gfx/vertex_attribute.hpp>
#include <mln/gfx/vertex_vector.hpp>
#include <mln/map/transform_state.hpp>
#include <mln/math/log2.hpp>
#include <mln/renderer/paint_parameters.hpp>
#include <mln/renderer/render_pass.hpp>
#include <mln/renderer/render_terrain.hpp>
#include <mln/renderer/update_parameters.hpp>
#include <mln/shaders/segment.hpp>
#include <mln/shaders/vehicle_puck_ubo.hpp>
#include <mln/util/constants.hpp>
#include <mln/util/convert.hpp>
#include <mln/util/mat4.hpp>
#include <mln/util/projection.hpp>
#include <mln/vehicle/vehicle_models.hpp>

#include <cmath>
#include <numbers>

namespace mln {

using namespace shaders;

namespace {

struct PuckVertex {
    std::array<float, 3> position;
    std::array<float, 3> normal;
    std::array<float, 3> color;
    float paint;
};
static_assert(sizeof(PuckVertex) == vehicle::vertexFloats * 4);

// The web's light, (−0.35, 0.45, 0.82) normalised, and how far past the body the shadow spreads
constexpr std::array<double, 3> light{-0.35, 0.45, 0.82};
constexpr double shadowSpread = 1.25;

enum Priority : int32_t {
    ShadowPriority,
    PunchPriority,
    ModelPriority,
};

std::array<double, 2> mercator(const LatLng& at) {
    const double pi = std::numbers::pi;
    return {(180 + at.longitude()) / 360,
            (180 - (180 / pi) * std::log(std::tan(pi / 4 + (at.latitude() * pi) / 360))) / 360};
}

} // namespace

void VehiclePuckPass::build(gfx::Context& context, VehicleModel which) {
    layerGroup->clearDrawables();
    shadow = punch = model = nullptr;
    built = which;

    const auto& mesh = vehicle::vehicleMesh(which);
    auto vertices = std::make_shared<gfx::VertexVector<PuckVertex>>();
    for (std::size_t i = 0; i < mesh.count; i++) {
        const float* v = mesh.vertices.data() + i * vehicle::vertexFloats;
        vertices->emplace_back(PuckVertex{{v[0], v[1], v[2]}, {v[3], v[4], v[5]}, {v[6], v[7], v[8]}, v[9]});
    }
    auto corners = std::make_shared<gfx::VertexVector<PuckVertex>>();
    for (const auto& [x, y] : std::array<std::array<float, 2>, 6>{{{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}}}) {
        corners->emplace_back(PuckVertex{{x, y, 0}, {0, 0, 1}, {0, 0, 0}, 0});
    }

    const auto make = [&](const std::shared_ptr<gfx::VertexVector<PuckVertex>>& data,
                          const std::string& name,
                          int32_t priority,
                          const auto& configure) -> gfx::Drawable* {
        const auto count = data->elements();
        auto attributes = context.createVertexAttributeArray();
        const auto share = [&](std::size_t id, std::size_t offset, gfx::AttributeDataType type) {
            if (const auto& attr = attributes->set(id)) {
                attr->setSharedRawData(data, static_cast<uint32_t>(offset), 0, sizeof(PuckVertex), type);
            }
        };
        share(idVehiclePuckPositionVertexAttribute, offsetof(PuckVertex, position), gfx::AttributeDataType::Float3);
        share(idVehiclePuckNormalVertexAttribute, offsetof(PuckVertex, normal), gfx::AttributeDataType::Float3);
        share(idVehiclePuckColorVertexAttribute, offsetof(PuckVertex, color), gfx::AttributeDataType::Float3);
        share(idVehiclePuckPaintVertexAttribute, offsetof(PuckVertex, paint), gfx::AttributeDataType::Float);
        std::vector<uint16_t> indices(count);
        for (std::size_t i = 0; i < count; i++) indices[i] = static_cast<uint16_t>(i);

        auto builder = context.createDrawableBuilder(name);
        builder->setShader(shader);
        builder->setRenderPass(RenderPass::Translucent);
        builder->setIs3D(true);
        builder->setEnableStencil(false);
        builder->setCullFaceMode(gfx::CullFaceMode::disabled());
        configure(*builder);
        builder->setVertexAttributes(std::move(attributes));
        builder->setRawVertices({}, count, gfx::AttributeDataType::Float3);
        const SegmentBase segment(0, 0, count, count);
        builder->setSegments(gfx::Triangles(),
                             std::make_shared<gfx::IndexVectorBase>(std::move(indices)),
                             &segment,
                             1);
        builder->flush(context);
        auto drawables = builder->clearDrawables();
        if (drawables.empty()) return nullptr;
        auto& drawable = drawables.front();
        drawable->setDrawPriority(priority);
        gfx::Drawable* raw = drawable.get();
        static_cast<LayerGroup&>(*layerGroup).addDrawable(std::move(drawable));
        return raw;
    };

    shadow = make(corners, "vehicle-puck/shadow", ShadowPriority, [](gfx::DrawableBuilder& builder) {
        builder.setEnableDepth(false);
        builder.setColorMode(gfx::ColorMode::alphaBlended());
    });
    // Depth only, at the far end of the 3D range: the web clears the depth buffer before drawing the model
    punch = make(vertices, "vehicle-puck/punch", PunchPriority, [](gfx::DrawableBuilder& builder) {
        builder.setEnableDepth(true);
        builder.setEnableColor(false);
        builder.setColorMode(gfx::ColorMode::unblended());
    });
    model = make(vertices, "vehicle-puck/model", ModelPriority, [](gfx::DrawableBuilder& builder) {
        builder.setEnableDepth(true);
        builder.setColorMode(gfx::ColorMode::unblended());
    });
    if (punch) {
        punch->setEnableColor(false);
        punch->setDepthModeOverride(
            gfx::DepthMode{.func = gfx::DepthFunctionType::Always, .mask = gfx::DepthMaskType::ReadWrite, .range = {1, 1}});
    }
    if (model) {
        model->setDepthModeOverride(gfx::DepthMode{
            .func = gfx::DepthFunctionType::LessEqual, .mask = gfx::DepthMaskType::ReadWrite, .range = {0, 1}});
    }
}

void VehiclePuckPass::update(gfx::ShaderRegistry& shaders,
                             gfx::Context& context,
                             const TransformState& state,
                             const UpdateParameters& parameters,
                             const RenderTerrain* terrain) {
    drawing = false;
    const auto& puck = parameters.vehiclePuck;
    if (!puck || state.isGlobeRendering() || state.getSize().isEmpty()) return;
    if (!shader) shader = context.getGenericShader(shaders, "VehiclePuckShader", gfx::ProjectionVariant::Mercator);
    if (!shader) return;
    if (!layerGroup) {
        layerGroup = context.createLayerGroup(0, /*initialCapacity=*/3, "vehicle-puck", /*renderToTerrain=*/false);
    }
    if (!layerGroup) return;
    if (built != puck->model) build(context, puck->model);
    if (!shadow || !punch || !model) return;

    const auto& mesh = vehicle::vehicleMesh(puck->model);
    const double lat = puck->position.latitude();
    const double perMetre = vehicle::perMetre(lat);
    const double scale = vehicle::vehicleScale(puck->model, mesh.length, state.getZoom(), lat);
    const double heading = util::deg2rad(puck->bearing);
    double elevation = 0;
    if (puck->elevation) {
        elevation = *puck->elevation;
    } else {
        if (terrain) elevation = terrain->getElevationForLatLng(puck->position).value_or(0);
        elevation += puck->lift;
    }

    // The extrusions' projection, as the objects take it, translated in doubles so the puck does not shimmer
    const TransformParameters transform(state);
    const auto& projection = terrain ? transform.projMatrix : transform.nearClippedProjMatrix;
    const double worldSize = Projection::worldSize(state.getScale());
    const double metresPerUnit = util::M2PI * util::EARTH_RADIUS_M * std::cos(util::deg2rad(state.getLatLng().latitude()));
    const auto [x, y] = mercator(puck->position);
    mat4 matrix;
    matrix::scale(matrix, projection, worldSize, worldSize, metresPerUnit);
    matrix::translate(matrix, matrix, x, y, elevation * perMetre);
#if !MLN_RENDER_BACKEND_OPENGL
    if (terrain) matrix::remapClipZToUnitRange(matrix);
#endif

    const double length = std::hypot(light[0], light[1], light[2]);
    VehiclePuckDrawableUBO ubo{
        .matrix = util::cast<float>(matrix),
        .frame = {static_cast<float>(std::cos(heading)),
                  static_cast<float>(std::sin(heading)),
                  static_cast<float>(perMetre * scale),
                  0},
        .paint = {static_cast<float>(vehicle::srgbToLinear(puck->color.r)),
                  static_cast<float>(vehicle::srgbToLinear(puck->color.g)),
                  static_cast<float>(vehicle::srgbToLinear(puck->color.b)),
                  0},
        .light = {static_cast<float>(light[0] / length),
                  static_cast<float>(light[1] / length),
                  static_cast<float>(light[2] / length),
                  0},
        .size = {static_cast<float>(mesh.width / 2 * shadowSpread), static_cast<float>(mesh.length / 2 * shadowSpread), 0, 0},
    };
    punch->mutableUniformBuffers().createOrUpdate(idVehiclePuckDrawableUBO, &ubo, context);
    model->mutableUniformBuffers().createOrUpdate(idVehiclePuckDrawableUBO, &ubo, context);
    ubo.frame[3] = 1;
    shadow->mutableUniformBuffers().createOrUpdate(idVehiclePuckDrawableUBO, &ubo, context);
    drawing = true;
}

void VehiclePuckPass::upload(gfx::UploadPass& uploadPass) {
    if (drawing) layerGroup->upload(uploadPass);
}

} // namespace mln
