#include <mln/renderer/globe_sky_pass.hpp>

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
#include <mln/shaders/globe_sky_ubo.hpp>
#include <mln/shaders/segment.hpp>
#include <mln/util/convert.hpp>

#if MLN_RENDER_BACKEND_OPENGL
#include <mln/gl/texture2d.hpp>
#elif MLN_RENDER_BACKEND_METAL
#include <mln/mtl/context.hpp>
#include <mln/mtl/renderer_backend.hpp>
#include <mln/mtl/texture2d.hpp>

#include <Metal/Metal.hpp>
#endif

#include <algorithm>
#include <cmath>
#include <cstring>

namespace mln {

namespace {

constexpr std::array<size_t, globeSkyImageCount> textureIDs = {shaders::idGlobeSkyNightLightsTexture,
                                                               shaders::idGlobeSkyMilkyWayTexture,
                                                               shaders::idGlobeSkyTransmittanceTexture,
                                                               shaders::idGlobeSkyCloudsTexture,
                                                               shaders::idGlobeSkyOceanTexture,
                                                               shaders::idGlobeSkyMoonTexture};

// The web's night colours and brightness, and how much the city lights show under the vector labels.
constexpr std::array<float, 3> satelliteNight = {0.004f, 0.008f, 0.02f};
constexpr std::array<float, 3> standardNight = {0.007f, 0.015f, 0.040f};
constexpr float standardLights = 0.5f;
// An image fades in over this long once it is first drawn, as the web's GlobeTexture does.
constexpr double fadeMilliseconds = 600;

double milliseconds(Duration duration) {
    return std::chrono::duration<double, std::milli>(duration).count();
}

gfx::Texture2D::SamplerState samplerFor(GlobeSkyImage kind) {
    // The transmittance lookup clamps and is not mipmapped; the others repeat around the planet.
    if (kind == GlobeSkyImage::Transmittance) {
        return {.filter = gfx::TextureFilterType::Linear,
                .wrapU = gfx::TextureWrapType::Clamp,
                .wrapV = gfx::TextureWrapType::Clamp,
                .maxAnisotropy = 1,
                .mipmapped = false};
    }
    return {.filter = gfx::TextureFilterType::Linear,
            .wrapU = gfx::TextureWrapType::Repeat,
            .wrapV = gfx::TextureWrapType::Clamp,
            .maxAnisotropy = 1,
            .mipmapped = true};
}

} // namespace

float GlobeSkyPass::blend(Slot& slot, TimePoint now, bool still) {
    if (!slot.uploaded) {
        return 0;
    }
    if (still) {
        return 1;
    }
    if (!slot.loadedAt) {
        slot.loadedAt = now;
    }
    const auto fade = static_cast<float>(std::min(1.0, milliseconds(now - *slot.loadedAt) / fadeMilliseconds));
    if (fade < 1) {
        animating = true;
    }
    return fade;
}

void GlobeSkyPass::update(gfx::ShaderRegistry& shaders,
                          gfx::Context& context,
                          const TransformState& state,
                          const UpdateParameters& parameters) {
    drawing = false;
    animating = false;
    const auto& options = parameters.globeSky;
    if (parameters.globeSkyImages) {
        for (std::size_t i = 0; i < globeSkyImageCount; ++i) {
            auto& slot = slots[i];
            const auto revision = parameters.globeSkyImages->revisions[i];
            if (revision != slot.revision && parameters.globeSkyImages->images[i]) {
                slot.revision = revision;
                slot.pending = parameters.globeSkyImages->images[i];
            }
        }
    }

    const double zoom = state.getZoom();
    if (!options || options->hidden || !state.isGlobeRendering() || state.getProjectionTransition() < 0.999 ||
        zoom >= 6) {
        return;
    }

    if (!shader) {
        shader = context.getGenericShader(shaders, "GlobeSkyShader", gfx::ProjectionVariant::Mercator);
    }
    if (!shader) {
        return;
    }

    // Uploaded here rather than in the upload pass, so a still render draws its images in its one frame.
    if (!placeholder) {
        placeholder = context.createTexture2D();
        placeholder->setSamplerConfiguration(samplerFor(GlobeSkyImage::Transmittance));
        placeholder->setImage(std::make_shared<PremultipliedImage>(Size{1, 1}));
        placeholder->upload();
    }
    for (std::size_t i = 0; i < globeSkyImageCount; ++i) {
        auto& slot = slots[i];
        if (!slot.pending || !slot.pending->valid()) {
            continue;
        }
        if (!slot.texture) {
            slot.texture = context.createTexture2D();
            slot.texture->setSamplerConfiguration(samplerFor(static_cast<GlobeSkyImage>(i)));
        }
        slot.texture->setFormat(gfx::TexturePixelType::RGBA, gfx::TextureChannelDataType::UnsignedByte);
        slot.texture->upload(slot.pending->data.get(), slot.pending->size);
        // Neither backend builds the mip chain on upload; like the web, every image but the transmittance lookup is
        // mipmapped.
        if (static_cast<GlobeSkyImage>(i) != GlobeSkyImage::Transmittance) {
#if MLN_RENDER_BACKEND_OPENGL
            static_cast<gl::Texture2D&>(*slot.texture).generateMipmaps();
#elif MLN_RENDER_BACKEND_METAL
            auto& mtlContext = static_cast<mtl::Context&>(context);
            if (auto* commandBuffer = mtlContext.getBackend().getCommandQueue()->commandBuffer()) {
                if (auto* blit = commandBuffer->blitCommandEncoder()) {
                    blit->generateMipmaps(static_cast<mtl::Texture2D&>(*slot.texture).getMetalTexture());
                    blit->endEncoding();
                }
                commandBuffer->commit();
            }
#endif
        }
        slot.pending.reset();
        slot.uploaded = true;
    }

    if (!layerGroup) {
        layerGroup = context.createLayerGroup(0, /*initialCapacity=*/1, "globe-sky", /*renderToTerrain=*/false);
    }
    if (layerGroup->getDrawableCount() == 0) {
        auto builder = context.createDrawableBuilder("globe-sky");
        builder->setShader(shader);
        builder->setRenderPass(RenderPass::Translucent);
        builder->setIs3D(false);
        builder->setEnableDepth(false);
        builder->setEnableStencil(false);
        builder->setColorMode(gfx::ColorMode::alphaBlended());
        builder->setCullFaceMode(gfx::CullFaceMode::disabled());
        builder->setVertexAttrId(shaders::idGlobeSkyPosVertexAttribute);
        // One triangle over the whole view, as the web's gl_VertexID one.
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

    const bool still = parameters.mode != MapMode::Continuous;
    const auto now = parameters.timePoint;
    const auto time = options->time.value_or(std::chrono::system_clock::now());
    const bool satellite = options->satellite;
    const bool lighting = options->lighting;
    const bool clouds = satellite || options->clouds;

    const vec3 sun = globe::sunDirection(time);
    const vec3 moon = globe::moonPosition(time);
    const auto galactic = globe::galacticRotation(time);
    const mat4& inverse = state.getInverseGlobeViewProjectionMatrix();

    const double target = lighting ? globe::meterExposure(inverse, sun) : 1.0;
    double exposureValue = target;
    if (!still) {
        exposureValue = exposure.update(target, milliseconds(now.time_since_epoch()));
        animating = animating || !exposure.settled();
    }

    const auto slot = [&](GlobeSkyImage kind) -> Slot& { return slots[static_cast<std::size_t>(kind)]; };
    const float lights = blend(slot(GlobeSkyImage::NightLights), now, still);
    const float galaxy = blend(slot(GlobeSkyImage::MilkyWay), now, still);
    const float atmosphere = blend(slot(GlobeSkyImage::Transmittance), now, still);
    const float cloudCover = blend(slot(GlobeSkyImage::Clouds), now, still);
    const float ocean = blend(slot(GlobeSkyImage::OceanMask), now, still);
    const float moonBlend = blend(slot(GlobeSkyImage::Moon), now, still);

    const float fade = static_cast<float>(1.0 - std::clamp((zoom - 4.0) / 2.0, 0.0, 1.0));
    const auto& night = satellite ? satelliteNight : standardNight;

    std::array<float, 16> galacticMatrix{};
    for (int column = 0; column < 3; ++column) {
        for (int row = 0; row < 3; ++row) {
            galacticMatrix[column * 4 + row] = static_cast<float>(galactic[column * 3 + row]);
        }
    }
    galacticMatrix[15] = 1;

    const shaders::GlobeSkyDrawableUBO ubo = {
        .inverse = util::cast<float>(inverse),
        .galactic = galacticMatrix,
        .sun = {static_cast<float>(sun[0]), static_cast<float>(sun[1]), static_cast<float>(sun[2]), lighting ? 1.0f : 0.0f},
        .moon = {static_cast<float>(moon[0]),
                 static_cast<float>(moon[1]),
                 static_cast<float>(moon[2]),
                 satellite ? 1.0f : 0.0f},
        .night = {night[0], night[1], night[2], satellite ? 0.09f : 0.16f},
        .blends = {lights * (satellite ? 1.0f : standardLights), galaxy, atmosphere, clouds ? cloudCover : 0.0f},
        .params = {satellite ? ocean : 0.0f, moonBlend, fade * fade * (3 - 2 * fade), parameters.pixelRatio},
        .exposure = {static_cast<float>(exposureValue), 0, 0, 0},
    };

    layerGroup->visitDrawables([&](gfx::Drawable& drawable) {
        drawable.mutableUniformBuffers().createOrUpdate(shaders::idGlobeSkyDrawableUBO, &ubo, context);
        for (std::size_t i = 0; i < globeSkyImageCount; ++i) {
            const auto& texture = slots[i].texture && slots[i].uploaded ? slots[i].texture : placeholder;
            drawable.setTexture(texture, textureIDs[i]);
        }
    });
    drawing = true;
}

void GlobeSkyPass::upload(gfx::UploadPass& uploadPass) {
    if (drawing) {
        layerGroup->upload(uploadPass);
    }
}

} // namespace mln
