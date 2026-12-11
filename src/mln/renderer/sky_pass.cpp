#include <mln/renderer/sky_pass.hpp>

#include <mln/gfx/color_mode.hpp>
#include <mln/gfx/context.hpp>
#include <mln/gfx/cull_face_mode.hpp>
#include <mln/gfx/drawable.hpp>
#include <mln/gfx/drawable_builder.hpp>
#include <mln/gfx/projection_variant.hpp>
#include <mln/gfx/shader_registry.hpp>
#include <mln/gfx/uniform_buffer.hpp>
#include <mln/gfx/upload_pass.hpp>
#include <mln/map/transform_state.hpp>
#include <mln/renderer/render_pass.hpp>
#include <mln/renderer/update_parameters.hpp>
#include <mln/shaders/segment.hpp>
#include <mln/util/projection.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace mln {

namespace {

// GL JS's maxMercatorHorizonAngle and the overlap below the ground's far edge, so no crack opens there
constexpr double maxHorizonAngle = 89.25 * M_PI / 180;
constexpr double horizonOverlap = 1;

/// GL JS's getMercatorSkyHorizon: how far above the view's centre the sky starts, in pixels. Where the far plane cuts
/// the ground short of the horizon, the sky starts there.
double horizonAboveCentre(const TransformState& state) {
    const double pitch = state.getPitch();
    const double cameraToCenter = state.getCameraToCenterDistance();
    const double mercatorHorizon = cameraToCenter * std::min(std::tan(M_PI / 2 - pitch) * 0.85,
                                                             std::tan(maxHorizonAngle - pitch));
    const double sinPitch = std::sin(pitch);
    if (sinPitch <= 1e-6) {
        return mercatorHorizon;
    }
    const double cosPitch = std::cos(pitch);
    const double pixelsPerMetre = 1 / Projection::getMetersPerPixelAtLatitude(state.getLatLng().latitude(),
                                                                              state.getZoom());
    const double cameraHeight = cameraToCenter * cosPitch + std::max(0.0, state.getCenterAltitude()) * pixelsPerMetre;
    if (cameraHeight <= 0) {
        return mercatorHorizon;
    }
    const double farHorizon = cameraToCenter * (cosPitch - cameraHeight / state.getFarZ()) / sinPitch -
                              horizonOverlap;
    return std::max(mercatorHorizon, farHorizon);
}

std::array<float, 4> premultiplied(const Color& color) {
    return {color.r, color.g, color.b, color.a};
}

} // namespace

shaders::SkyDrawableUBO SkyPass::uniformsFor(const TransformState& state,
                                             float pixelRatio,
                                             const Color& skyColor,
                                             const Color& horizonColor,
                                             const Color& fogColor,
                                             float skyHorizonBlend) {
    const auto& size = state.getSize();
    const auto offset = state.getCenterOffset();
    const double horizon = horizonAboveCentre(state);
    const double sinRoll = std::sin(state.getRoll());
    const double cosRoll = std::cos(state.getRoll());
    // In framebuffer pixels with y down: up the sky is (−sin roll, −cos roll)
    const double centreX = size.width / 2.0 + offset.x;
    const double centreY = size.height / 2.0 + offset.y;
    return {.sky_color = premultiplied(skyColor),
            .horizon_color = premultiplied(horizonColor),
            .fog_color = premultiplied(fogColor),
            .horizon = {static_cast<float>((centreX - horizon * sinRoll) * pixelRatio),
                        static_cast<float>((centreY - horizon * cosRoll) * pixelRatio)},
            .horizon_normal = {static_cast<float>(-sinRoll), static_cast<float>(-cosRoll)},
            .sky_horizon_blend = static_cast<float>(skyHorizonBlend * size.height / 2.0 * pixelRatio),
            .framebuffer_height = static_cast<float>(size.height * pixelRatio),
            .pad1 = 0,
            .pad2 = 0};
}

void SkyPass::update(gfx::ShaderRegistry& shaders,
                     gfx::Context& context,
                     const TransformState& state,
                     const UpdateParameters& parameters) {
    drawing = false;
    if (!parameters.sky || state.isGlobeRendering() || state.getSize().isEmpty()) {
        return;
    }
    if (!shader) {
        shader = context.getGenericShader(shaders, "SkyShader", gfx::ProjectionVariant::Mercator);
    }
    if (!shader) {
        return;
    }
    if (!layerGroup) {
        layerGroup = context.createLayerGroup(0, /*initialCapacity=*/1, "sky", /*renderToTerrain=*/false);
    }
    if (layerGroup->getDrawableCount() == 0) {
        auto builder = context.createDrawableBuilder("sky");
        builder->setShader(shader);
        builder->setRenderPass(RenderPass::Opaque);
        builder->setIs3D(false);
        builder->setEnableDepth(false);
        builder->setEnableStencil(false);
        builder->setColorMode(gfx::ColorMode::unblended());
        builder->setCullFaceMode(gfx::CullFaceMode::disabled());
        builder->setVertexAttrId(shaders::idSkyPosVertexAttribute);
        // One triangle over the whole view
        const std::array<int16_t, 6> corners = {-1, -1, 3, -1, -1, 3};
        std::vector<uint8_t> vertices(sizeof(corners));
        std::memcpy(vertices.data(), corners.data(), sizeof(corners));
        builder->setRawVertices(std::move(vertices), 3, gfx::AttributeDataType::Short2);
        const SegmentBase segment(0, 0, 3, 3);
        builder->setSegments(gfx::Triangles(), std::vector<uint16_t>{0, 1, 2}, &segment, 1);
        builder->flush(context);
        for (auto& drawable : builder->clearDrawables()) {
            layerGroup->addDrawable(std::move(drawable));
        }
    }

    const auto sky = parameters.sky->evaluate(static_cast<float>(state.getZoom()));
    const auto ubo = uniformsFor(
        state, parameters.pixelRatio, sky.skyColor, sky.horizonColor, sky.fogColor, sky.skyHorizonBlend);
    layerGroup->visitDrawables([&](gfx::Drawable& drawable) {
        drawable.mutableUniformBuffers().createOrUpdate(shaders::idSkyDrawableUBO, &ubo, context);
    });
    drawing = true;
}

void SkyPass::upload(gfx::UploadPass& uploadPass) {
    if (drawing) {
        layerGroup->upload(uploadPass);
    }
}

} // namespace mln
