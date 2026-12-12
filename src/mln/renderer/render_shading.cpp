#include <mln/renderer/render_shading.hpp>
#include <mln/renderer/layers/render_deck_layer.hpp>
#include <mln/renderer/layers/render_tunnel_layer.hpp>
#include <mln/style/layers/tunnel_layer_impl.hpp>
#include <mln/style/layers/deck_layer_impl.hpp>

#include <mln/renderer/layers/render_object_layer.hpp>
#include <mln/style/layers/object_layer_impl.hpp>
#include <mln/renderer/layers/render_landmark_layer.hpp>
#include <mln/style/layers/landmark_layer_impl.hpp>

#include <mln/gfx/command_encoder.hpp>
#include <mln/gfx/context.hpp>
#include <mln/gfx/cull_face_mode.hpp>
#include <mln/gfx/vertex_attribute.hpp>
#include <mln/gfx/drawable_builder.hpp>
#include <mln/gfx/render_pass.hpp>
#include <mln/gfx/shader_registry.hpp>
#include <mln/math/angles.hpp>
#include <mln/renderer/layer_group.hpp>
#include <mln/renderer/layers/render_fill_extrusion_layer.hpp>
#include <mln/renderer/paint_parameters.hpp>
#include <mln/renderer/render_orchestrator.hpp>
#include <mln/renderer/render_static_data.hpp>
#include <mln/renderer/render_terrain.hpp>
#include <mln/renderer/render_tree.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/shaders/shading_ubo.hpp>
#include <mln/shading/shading_frame.hpp>
#include <mln/style/layers/fill_extrusion_layer_impl.hpp>
#include <mln/util/constants.hpp>
#include <mln/util/convert.hpp>
#include <mln/util/mat4.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mln {

using namespace shaders;
using shading::Mat4;

namespace {

/// An occlusion's radius in blur sigmas: where a gaussian's tail meets the eye as `exp(-3 d / radius)` does
constexpr double radiusInSigmas = 2.1;

std::array<double, 2> mercator(const LatLng& latLng) {
    const double x = (latLng.longitude() + 180) / 360;
    const double sine = std::sin(latLng.latitude() * std::numbers::pi / 180);
    const double y = 0.5 - 0.25 * std::log((1 + sine) / (1 - sine)) / std::numbers::pi;
    return {x, y};
}

std::array<float, 16> toFloat(const Mat4& m) {
    std::array<float, 16> out{};
    for (std::size_t i = 0; i < 16; i++) out[i] = static_cast<float>(m[i]);
    return out;
}

constexpr std::array<float, 16> identity = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

Mat4 tileToMercator(const OverscaledTileID& id, double perMetre) {
    return shading::tileToMercator(id.canonical.z, id.canonical.x, id.canonical.y, id.wrap, perMetre);
}

} // namespace

RenderShading::RenderShading() = default;
RenderShading::~RenderShading() = default;

void RenderShading::setOptions(std::shared_ptr<const ShadingOptions> options_) {
    options = std::move(options_);
}

double RenderShading::groundOpacity() const {
    return options ? shading::groundOpacity(*options, zoom) : 0;
}

void RenderShading::ensureResources(gfx::Context& context, gfx::ShaderRegistry& shaders) {
    if (!shadedUBO) {
        const ShadingUBO none{};
        shadedUBO = context.createUniformBuffer(&none, sizeof(none));
        plainUBO = context.createUniformBuffer(&none, sizeof(none));
    }
    if (!emptySun.texture) {
        emptySun.texture = context.createShadowMapTexture({1, 1});
        emptyColor.texture = context.createOffscreenTexture(
            {1, 1}, gfx::TextureChannelDataType::UnsignedByte, /*depth=*/false, /*stencil=*/false);
    }
    if (!blurShader)
        blurShader = context.getGenericShader(shaders, "ShadingBlurShader", gfx::ProjectionVariant::Mercator);
    if (!groundShader)
        groundShader = context.getGenericShader(shaders, "ShadingGroundShader", gfx::ProjectionVariant::Mercator);
    if (quadGroup || !blurShader || !groundShader) return;

    quadGroup = context.createLayerGroup(0, /*initialCapacity=*/5, "shading", false);
    if (!quadGroup) return;
    auto vertices = std::make_shared<gfx::VertexVector<HeatmapTextureLayoutVertex>>(
        RenderStaticData::heatmapTextureVertices());
    const auto build = [&](const gfx::ShaderProgramBasePtr& shader, const std::string& name, gfx::ColorMode colorMode) {
        auto attributes = context.createVertexAttributeArray();
        if (const auto& attr = attributes->set(idShadingQuadPosVertexAttribute)) {
            attr->setSharedRawData(vertices,
                                   offsetof(HeatmapTextureLayoutVertex, a1),
                                   /*vertexOffset=*/0,
                                   sizeof(HeatmapTextureLayoutVertex),
                                   gfx::AttributeDataType::Short2);
        }
        auto builder = context.createDrawableBuilder(name);
        builder->setShader(shader);
        builder->setRenderPass(RenderPass::Translucent);
        builder->setEnableDepth(false);
        builder->setEnableStencil(false);
        builder->setColorMode(colorMode);
        builder->setCullFaceMode(gfx::CullFaceMode::disabled());
        builder->setVertexAttributes(std::move(attributes));
        builder->setRawVertices({}, vertices->elements(), gfx::AttributeDataType::Short2);
        auto segments = RenderStaticData::heatmapTextureSegments();
        builder->setSegments(
            gfx::Triangles(), RenderStaticData::quadTriangleIndices().vector(), segments.data(), segments.size());
        builder->flush(context);
        auto drawables = builder->clearDrawables();
        if (drawables.empty()) return static_cast<gfx::Drawable*>(nullptr);
        gfx::Drawable* drawable = drawables.front().get();
        static_cast<LayerGroup&>(*quadGroup).addDrawable(std::move(drawables.front()));
        return drawable;
    };
    for (auto& drawable : occlusionBlur) drawable = build(blurShader, "shading-blur", gfx::ColorMode::unblended());
    for (auto& drawable : lightsBlur) drawable = build(blurShader, "shading-blur", gfx::ColorMode::unblended());
    ground = build(groundShader, "shading-ground", gfx::ColorMode::alphaBlended());
}

void RenderShading::castKey(Key& key, double zoom_, const PaintParameters& parameters) const {
    for (const RenderFillExtrusionLayer& layer : castLayers) {
        layer.castKey(key, zoom_, parameters);
    }
    for (const ShadingCaster& caster : casters) caster.castKey(key);
}

void RenderShading::prepare(gfx::Context& context,
                            gfx::ShaderRegistry& shaders,
                            PaintParameters& parameters,
                            const RenderTree& renderTree) {
    ensureResources(context, shaders);
    frame.reset();
    occlusion.reset();
    lights.reset();
    groundRegion.reset();
    groundLayer.clear();
    castLayers.clear();
    casters.clear();
    drawSun = drawOcclusion = drawLights = false;
    deferred = false;
    std::vector<std::reference_wrapper<RenderObjectLayer>> objectLayers;
    std::vector<std::reference_wrapper<RenderLandmarkLayer>> landmarkLayers;
    std::vector<std::reference_wrapper<RenderDeckLayer>> deckLayers;
    std::vector<std::reference_wrapper<RenderTunnelLayer>> tunnelLayers;
    for (const LayerRenderItem& item : renderTree.getLayerRenderItemMap()) {
        auto& layer = item.layer.get();
        if (layer.baseImpl->getTypeInfo() == style::ObjectLayer::Impl::staticTypeInfo()) {
            objectLayers.emplace_back(static_cast<RenderObjectLayer&>(layer));
        }
        if (layer.baseImpl->getTypeInfo() == style::DeckLayer::Impl::staticTypeInfo()) {
            deckLayers.emplace_back(static_cast<RenderDeckLayer&>(layer));
        }
        if (layer.baseImpl->getTypeInfo() == style::TunnelLayerImpl::staticTypeInfo()) {
            tunnelLayers.emplace_back(static_cast<RenderTunnelLayer&>(layer));
        }
        if (layer.baseImpl->getTypeInfo() == style::LandmarkLayer::Impl::staticTypeInfo() &&
            static_cast<RenderLandmarkLayer&>(layer).draws()) {
            landmarkLayers.emplace_back(static_cast<RenderLandmarkLayer&>(layer));
        }
    }

    const auto& state = parameters.state;
    zoom = state.getZoom();
    pitch = util::rad2deg(state.getPitch());
    active = options && options->enabled && zoom >= options->minZoom && emptySun.texture && quadGroup;
    if (active) {
        for (const LayerRenderItem& item : renderTree.getLayerRenderItemMap()) {
            auto& layer = item.layer.get();
            if (layer.baseImpl->getTypeInfo() != style::FillExtrusionLayer::Impl::staticTypeInfo() || layer.isMuted()) {
                continue;
            }
            auto& extrusions = static_cast<RenderFillExtrusionLayer&>(layer);
            if (extrusions.castsShadows()) castLayers.emplace_back(extrusions);
        }
        for (RenderObjectLayer& layer : objectLayers) {
            if (!layer.isMuted()) casters.emplace_back(layer);
        }
        for (RenderLandmarkLayer& layer : landmarkLayers) {
            if (!layer.isMuted()) casters.emplace_back(layer);
        }
        for (RenderDeckLayer& layer : deckLayers) {
            if (!layer.isMuted()) casters.emplace_back(layer);
        }
        for (RenderTunnelLayer& layer : tunnelLayers) {
            if (!layer.isMuted()) casters.emplace_back(layer);
        }
        // Flat ground is shaded only under a casting building layer, as on the web
        if (!castLayers.empty()) groundLayer = castLayers.front().get().getID();
        fade = shading::visibility(*options, pitch);
        const bool casting = std::ranges::any_of(castLayers,
                                                 [](const RenderFillExtrusionLayer& l) { return l.hasCasts(); }) ||
                             std::ranges::any_of(casters, [](const ShadingCaster& c) { return c.hasCasts(); });
        if (fade > 0 && casting) {
            const auto [cx, cy] = mercator(state.getLatLng(LatLng::Unwrapped));
            const auto& o = *options;
            Key cast;
            castKey(cast, zoom, parameters);
            const auto size = state.getSize();
            const bool continuous = parameters.mapMode == MapMode::Continuous;
            const auto now = parameters.timePoint;
            const auto camC = state.getLatLng();
            const bool camMovedNow =
                state.isChanging() ||
                (!std::isnan(lastCamLat) &&
                 (std::abs(camC.latitude() - lastCamLat) > 1e-7 || std::abs(camC.longitude() - lastCamLng) > 1e-7 ||
                  std::abs(state.getZoom() - lastCamZoom) > 1e-4 || std::abs(state.getPitch() - lastCamPitch) > 1e-4 ||
                  std::abs(state.getBearing() - lastCamBearing) > 1e-4));
            lastCamLat = camC.latitude();
            lastCamLng = camC.longitude();
            lastCamZoom = state.getZoom();
            lastCamPitch = state.getPitch();
            lastCamBearing = state.getBearing();
            if (camMovedNow) {
                lastCameraMoveTime = now;
                cameraEverMoved = true;
            }
            constexpr auto gestureCooldown = Milliseconds(400);
            const bool moving = continuous &&
                                (camMovedNow || (cameraEverMoved && (now - lastCameraMoveTime) < gestureCooldown));
            constexpr auto movingOverheadInterval = Milliseconds(250);
            constexpr auto movingSunInterval = Milliseconds(500);
            const auto sameRegion = [](const shading::Region& a, const shading::Region& b) {
                return a.x == b.x && a.y == b.y && a.half == b.half;
            };
            const auto regionCovers = [](const shading::Region& r, double x, double y, double targetHalf) {
                return std::max(std::abs(x - r.x), std::abs(y - r.y)) <= r.half * 0.4 &&
                       targetHalf >= r.half * 0.5 && targetHalf <= r.half * 1.5;
            };
            bool overheadScheduled = false;

            const bool wantOcclusion = o.groundOcclusion && o.aoIntensity > 0;
            const bool wantLights = o.lightIntensity > 0;
            if (wantOcclusion || wantLights) {
                // Occlusion and lamplight share occlusionMatrix() in receivers, so they always stay on one region.
                const auto view = shading::overhead(zoom, cx, cy);
                Key occKey;
                Key litKey;
                bool needOcc = false;
                bool needLit = false;
                if (wantOcclusion) {
                    const double radius = shading::occlusionRadius(
                        o, view.zoom, view.region.y, size.width, size.height, parameters.pixelRatio);
                    const double sigma = shading::sigmaTexels(radius / radiusInSigmas, view.region);
                    occlusion = GroundMap{.region = view.region,
                                          .uv = view.uv,
                                          .overhead = view.overhead,
                                          .radius = radius,
                                          .sigma = sigma};
                    occKey = Key{view.region.x, view.region.y, view.region.half, sigma};
                    occKey.insert(occKey.end(), cast.begin(), cast.end());
                    needOcc = occKey != occlusionKey;
                } else {
                    occlusionKey.clear();
                    bakedOcclusion.reset();
                }
                if (wantLights) {
                    const double sigma = shading::sigmaTexels(o.lightBlur, view.region);
                    lights = GroundMap{
                        .region = view.region, .uv = view.uv, .overhead = view.overhead, .radius = 0, .sigma = sigma};
                    litKey = Key{view.region.x, view.region.y, view.region.half, sigma};
                    if (o.facades) {
                        const auto& f = *o.facades;
                        litKey.insert(litKey.end(), {1, f.night, f.litScale});
                    } else {
                        litKey.push_back(0);
                    }
                    litKey.insert(litKey.end(), cast.begin(), cast.end());
                    needLit = litKey != lightsKey;
                } else {
                    lightsKey.clear();
                    bakedLights.reset();
                }

                if (needOcc || needLit) {
                    const bool haveOcc = !wantOcclusion || (bakedOcclusion.has_value() && blurred[0].texture != nullptr);
                    const bool haveLit = !wantLights || (bakedLights.has_value() && lit[0].texture != nullptr);
                    const bool paired = !wantOcclusion || !wantLights ||
                                        (haveOcc && haveLit && sameRegion(bakedOcclusion->region, bakedLights->region));
                    const shading::Region* ref =
                        wantOcclusion && bakedOcclusion ? &bakedOcclusion->region
                                                        : (wantLights && bakedLights ? &bakedLights->region : nullptr);
                    const bool canReuse =
                        continuous && haveOcc && haveLit && paired && ref && regionCovers(*ref, cx, cy, view.region.half);
                    if (canReuse && moving && (now - lastOverheadBake) < movingOverheadInterval) {
                        if (wantOcclusion) occlusion = bakedOcclusion;
                        if (wantLights) lights = bakedLights;
                        deferred = true;
                    } else {
                        const bool regionChanged =
                            (wantOcclusion && (!bakedOcclusion || !sameRegion(bakedOcclusion->region, view.region))) ||
                            (wantLights && (!bakedLights || !sameRegion(bakedLights->region, view.region)));
                        if (wantOcclusion && (needOcc || regionChanged)) {
                            drawOcclusion = true;
                            occlusionKey = std::move(occKey);
                        }
                        if (wantLights && (needLit || regionChanged)) {
                            drawLights = true;
                            lightsKey = std::move(litKey);
                        }
                        overheadScheduled = drawOcclusion || drawLights;
                    }
                }
            } else {
                occlusionKey.clear();
                bakedOcclusion.reset();
                lightsKey.clear();
                bakedLights.reset();
            }

            if (o.sunShadows && o.shadowAlpha > 0.001) {
                std::array<std::array<double, 2>, 4> corners{};
                const std::array<ScreenCoordinate, 4> screen{
                    {{0, 0},
                     {static_cast<double>(size.width), 0},
                     {static_cast<double>(size.width), static_cast<double>(size.height)},
                     {0, static_cast<double>(size.height)}}};
                // The ground in sight: the view's corners on the ground at the centre's height. A corner past the
                // horizon crosses that plane behind the camera, as on the web (screenPointToMercatorCoordinateAtZ).
                const double groundHeight =
                    parameters.terrain ? parameters.terrain->getElevationForLatLng(state.getLatLng()).value_or(0) : 0;
                for (std::size_t i = 0; i < 4; i++) {
                    corners[i] = mercator(state.screenCoordinateToLatLngOnPlane(screen[i], groundHeight));
                }
                const auto region = shading::sunRegion(cx, cy, corners, zoom);
                const double floor = std::round(groundHeight / 25) * 25;
                const auto light = shading::sunLightMatrix(
                    {.region = region,
                     .toward = {o.shadowOffset[0] * o.heightScale, o.shadowOffset[1] * o.heightScale, -1},
                     .floor = floor,
                     .ceiling = o.sunCeiling,
                     .size = o.shadowMapSize});
                frame = SunFrame{.light = light, .region = region, .size = o.shadowMapSize};
                if (!sunTarget.texture || sunTarget.size != o.shadowMapSize) {
                    sunTarget.texture = context.createShadowMapTexture({o.shadowMapSize, o.shadowMapSize});
                    sunTarget.size = o.shadowMapSize;
                    sunKey.clear();
                    bakedFrame.reset();
                }
                Key key{static_cast<double>(o.shadowMapSize)};
                key.insert(key.end(), light.light.begin(), light.light.end());
                key.insert(key.end(), cast.begin(), cast.end());
                drawSun = key != sunKey;
                if (drawSun) {
                    const bool canReuse = continuous && bakedFrame.has_value() && sunTarget.texture != nullptr &&
                                          regionCovers(bakedFrame->region, cx, cy, region.half);
                    const bool throttled = moving && (now - lastSunBake) < movingSunInterval;
                    if (canReuse && (throttled || overheadScheduled)) {
                        drawSun = false;
                        frame = bakedFrame;
                        deferred = true;
                    } else {
                        sunKey = std::move(key);
                    }
                }
            } else {
                sunKey.clear();
                bakedFrame.reset();
            }
        }
    }
    if (frame) {
        groundRegion = frame->region;
    } else if (occlusion) {
        groundRegion = occlusion->region;
    } else if (lights) {
        groundRegion = lights->region;
    }

    // Targets for the maps drawn this frame
    const auto colorTarget = [&](Target& target, uint32_t size, bool mipmapped) {
        if (target.texture && target.size == size) return;
        target.texture = context.createOffscreenTexture(
            {size, size}, gfx::TextureChannelDataType::UnsignedByte, /*depth=*/false, /*stencil=*/false);
        if (mipmapped) target.texture->setMipmapped(true, 1);
        target.size = size;
    };
    const auto blurTargets = [&](std::array<Target, 2>& targets, double sigma) {
        const uint32_t size = shading::occlusionSize >> shading::blurLevel(sigma);
        for (auto& target : targets) colorTarget(target, size, false);
    };
    if (occlusion) {
        colorTarget(coverage, shading::occlusionSize, true);
        blurTargets(blurred, occlusion->sigma);
    }
    if (lights) {
        colorTarget(lamps, shading::occlusionSize, true);
        blurTargets(lit, lights->sigma);
    }

    updateUniforms(context, parameters);
    for (RenderObjectLayer& layer : objectLayers) layer.receive(context, *this);
    for (RenderLandmarkLayer& layer : landmarkLayers) layer.receive(context, *this);
    for (RenderDeckLayer& layer : deckLayers) layer.receive(context, *this);
    for (RenderTunnelLayer& layer : tunnelLayers) layer.receive(context, *this);
}

void RenderShading::updateUniforms(gfx::Context& context, const PaintParameters& parameters) {
    ShadingUBO ubo{};
    lightStrength = 0;
    if (active && options) {
        const auto& o = *options;
        const double groundShare = groundOpacity() * o.opacity;
        std::array<double, 2> occlusionStrength{0, 1};
        if (occlusion) {
            const auto size = parameters.state.getSize();
            // Baked at the widest radius of its half zoom; the power narrows it to this zoom's
            const double now = shading::occlusionRadius(
                o, zoom, occlusion->region.y, size.width, size.height, parameters.pixelRatio);
            const double narrow = std::pow(occlusion->radius / now, 2);
            occlusionStrength = {o.aoIntensity * groundShare * fade * shading::occlusionPitchFade(o, pitch),
                                 std::max(narrow, 1.0)};
        }
        const double light = lights ? o.lightIntensity * groundShare : 0;
        lightStrength = light;
        const auto f = [](double v) {
            return static_cast<float>(v);
        };
        ubo.sun = {f(frame ? fade : 0),
                   f(frame ? 1.0 / frame->size : 0),
                   f(frame ? frame->light.depthPerMetre * frame->light.texelMetres : 0),
                   0};
        ubo.occlusion_ground = {f(occlusionStrength[0]),
                                f(occlusionStrength[1]),
                                f(o.heightScale * std::hypot(o.shadowOffset[0], o.shadowOffset[1])),
                                f(o.shadowAlpha * groundShare)};
        ubo.shadow_color = {o.shadowColor[0], o.shadowColor[1], o.shadowColor[2], 0};
        ubo.light = {f(o.spillColor[0] * light), f(o.spillColor[1] * light), f(o.spillColor[2] * light), f(light)};
        ubo.shade = {o.strength, std::max(0.01f, o.band), o.edge, o.edgeWidth};
        ubo.sun_tint = {o.sunTint[0], o.sunTint[1], o.sunTint[2], o.wallRise};
        ubo.sky_tint = {o.skyTint[0], o.skyTint[1], o.skyTint[2], o.roofLift};
        ubo.shade_flags = {1, o.facades ? 1.0f : 0.0f, std::max(o.lightHeight, 0.01f), 0};
        if (o.facades) {
            const auto& facades = *o.facades;
            ubo.glass = {facades.glass[0], facades.glass[1], facades.glass[2], facades.glassMix};
            ubo.window_light = {
                facades.windowLight[0], facades.windowLight[1], facades.windowLight[2], facades.windowGlow};
            ubo.facade = {facades.night, facades.litScale, 0, 0};
        }
    }
    shadedUBO->update(&ubo, sizeof(ubo));
    ubo.shade_flags[0] = 0;
    plainUBO->update(&ubo, sizeof(ubo));

    if (ground && groundRegion && !parameters.terrain) {
        const auto& state = parameters.state;
        const double worldSize = util::tileSize_D * state.getScale();
        mat4 camera;
        matrix::identity(camera);
        matrix::scale(camera, camera, worldSize, worldSize, 1);
        matrix::multiply(camera, parameters.transformParams.projMatrix, camera);
#if !MLN_RENDER_BACKEND_OPENGL
        matrix::remapClipZToUnitRange(camera);
#endif
        Mat4 cameraMatrix{};
        std::copy(camera.begin(), camera.end(), cameraMatrix.begin());
        const auto quad = shading::regionQuad(*groundRegion);
        const auto groundMap = occlusion ? occlusion : lights;
        const ShadingGroundDrawableUBO groundUBO{
            .matrix = toFloat(shading::multiply(cameraMatrix, quad)),
            .sun_matrix = frame ? toFloat(shading::multiply(frame->light.light, quad)) : identity,
            .occlusion_matrix = groundMap ? toFloat(shading::multiply(groundMap->uv, quad)) : identity};
        ground->mutableUniformBuffers().createOrUpdate(idShadingGroundDrawableUBO, &groundUBO, context);
        ground->mutableUniformBuffers().set(idShadingGroundShadingUBO, plainUBO);
        ground->setTexture(getSunTexture(), idShadingGroundSunShadowTexture);
        ground->setTexture(getOcclusionTexture(), idShadingGroundOcclusionTexture);
        ground->setTexture(getLightsTexture(), idShadingGroundLightsTexture);
    }
}

bool RenderShading::shades(const std::string& layerID) const {
    return active && std::ranges::any_of(
                         castLayers, [&](const RenderFillExtrusionLayer& layer) { return layer.getID() == layerID; });
}

bool RenderShading::shadesGround() const {
    return active && (frame || occlusion || lights);
}

const gfx::Texture2DPtr& RenderShading::getSunTexture() const {
    return (frame && sunTarget.texture ? sunTarget : emptySun).texture->getTexture();
}

const gfx::Texture2DPtr& RenderShading::getOcclusionTexture() const {
    return (occlusion && blurred[0].texture ? blurred[0] : emptyColor).texture->getTexture();
}

const gfx::Texture2DPtr& RenderShading::getLightsTexture() const {
    return (lights && lit[0].texture ? lit[0] : emptyColor).texture->getTexture();
}

std::array<float, 16> RenderShading::sunMatrix(const OverscaledTileID& id) const {
    if (!frame) return identity;
    return toFloat(shading::multiply(frame->light.light, tileToMercator(id, frame->light.perMetre)));
}

std::array<float, 16> RenderShading::occlusionMatrix(const OverscaledTileID& id) const {
    const auto& map = occlusion ? occlusion : lights;
    if (!map) return identity;
    return toFloat(shading::multiply(map->uv, tileToMercator(id, 0)));
}

void RenderShading::upload(gfx::UploadPass& uploadPass) {
    if (quadGroup) quadGroup->upload(uploadPass);
    for (RenderFillExtrusionLayer& layer : castLayers) {
        layer.uploadCasts(uploadPass);
    }
    for (ShadingCaster& caster : casters) {
        caster.uploadCasts(uploadPass);
    }
}

namespace {

/// Draws into a target in a pass of its own, as RenderTarget does
template <typename Draw>
void inPass(gfx::Context& context,
            PaintParameters& parameters,
            gfx::OffscreenTexture& target,
            const char* name,
            std::optional<Color> clearColor,
            std::optional<float> clearDepth,
            Draw&& draw) {
    parameters.renderPass = parameters.encoder->createRenderPass(
        name, {.renderable = target, .clearColor = clearColor, .clearDepth = clearDepth, .clearStencil = std::nullopt});
#if MLN_RENDER_BACKEND_OPENGL
    parameters.updateStencilBufferAvailability();
#endif
    context.bindGlobalUniformBuffers(*parameters.renderPass);
    const auto size = target.getSize();
    parameters.scissorRect = {.x = 0, .y = 0, .width = size.width, .height = size.height};
    draw();
    context.unbindGlobalUniformBuffers(*parameters.renderPass);
    parameters.renderPass.reset();
    parameters.encoder->present(target);
}

} // namespace

void RenderShading::drawCasts(int pass,
                              RenderOrchestrator& orchestrator,
                              PaintParameters& parameters,
                              const std::function<Mat4(const OverscaledTileID&)>& tileMatrix) {
    for (RenderFillExtrusionLayer& layer : castLayers) {
        layer.drawCast(
            static_cast<RenderFillExtrusionLayer::CastPass>(pass), orchestrator, parameters, tileMatrix, shadedUBO);
    }
    const auto cast = static_cast<RenderFillExtrusionLayer::CastPass>(pass);
    if (cast == RenderFillExtrusionLayer::CastPass::Lit) return;
    const bool sun = cast == RenderFillExtrusionLayer::CastPass::Sun;
    if (sun && !frame) return;
    if (!sun && !occlusion) return;
    // Objects too short to show in the map are left out: two of the sun's texels, or what closes in the ground.
    constexpr double sunMinTexels = 2, occludingHeight = 2.5;
    const auto perMetre = 1 / (util::M2PI * util::EARTH_RADIUS_M *
                               std::cos(util::deg2rad(parameters.state.getLatLng().latitude())));
    const double least = (sun ? sunMinTexels * frame->light.texelMetres : occludingHeight) * perMetre;
    for (ShadingCaster& caster : casters) {
        caster.drawCast(sun, orchestrator, parameters, sun ? frame->light.light : occlusion->overhead, least);
    }
}

void RenderShading::blur(RenderOrchestrator&,
                         PaintParameters& parameters,
                         const gfx::Texture2DPtr& source,
                         std::array<Target, 2>& targets,
                         std::array<gfx::Drawable*, 2>& drawables,
                         double sigma) {
    auto& context = parameters.context;
    const int level = shading::blurLevel(sigma);
    const auto size = static_cast<float>(targets[0].size);
    const float spread = std::max(static_cast<float>(sigma / std::exp2(level) / 1.5), 0.1f);
    const std::array<std::pair<gfx::Texture2DPtr, ShadingBlurUBO>, 2> passes{{
        {source, {.step = {1.5f / size, 0}, .blur = {spread, static_cast<float>(level)}}},
        {targets[1].texture->getTexture(), {.step = {0, 1.5f / size}, .blur = {spread, 0}}},
    }};
    for (std::size_t i = 0; i < 2; i++) {
        auto* drawable = drawables[i];
        if (!drawable) return;
        drawable->setTexture(passes[i].first, idShadingBlurImageTexture);
        drawable->mutableUniformBuffers().createOrUpdate(idShadingBlurUBO, &passes[i].second, context);
        inPass(context, parameters, *targets[1 - i].texture, "shading blur", Color{0, 0, 0, 0}, std::nullopt, [&] {
            drawable->draw(parameters);
        });
    }
}

void RenderShading::renderMaps(RenderOrchestrator& orchestrator, PaintParameters& parameters) {
    if (!emptySun.texture) return;
    auto& context = parameters.context;
    const auto savedPass = parameters.pass;
    const auto savedRange = parameters.depthRangeSize;
    const auto savedScissor = parameters.scissorRect;
    parameters.pass = RenderPass::Translucent;
    parameters.depthRangeSize = 1;

    if (!placeholdersCleared) {
        inPass(context, parameters, *emptySun.texture, "shading empty sun", std::nullopt, 1.0f, [] {});
        inPass(context, parameters, *emptyColor.texture, "shading empty", Color{0, 0, 0, 0}, std::nullopt, [] {});
        placeholdersCleared = true;
    }

    if (occlusion && drawOcclusion) {
        const auto overhead = occlusion->overhead;
        inPass(context, parameters, *coverage.texture, "shading occlusion", Color{0, 0, 0, 0}, std::nullopt, [&] {
            drawCasts(static_cast<int>(RenderFillExtrusionLayer::CastPass::Occlusion),
                      orchestrator,
                      parameters,
                      [&](const OverscaledTileID& id) { return shading::multiply(overhead, tileToMercator(id, 0)); });
        });
        blur(orchestrator, parameters, coverage.texture->getTexture(), blurred, occlusionBlur, occlusion->sigma);
        bakedOcclusion = occlusion;
        lastOverheadBake = parameters.timePoint;
        drawn.occlusion++;
        context.renderingStats().numShadingMapsDrawn++;
    }
    if (frame && drawSun) {
        const auto light = frame->light;
        inPass(context, parameters, *sunTarget.texture, "shading sun", std::nullopt, 1.0f, [&] {
            drawCasts(static_cast<int>(RenderFillExtrusionLayer::CastPass::Sun),
                      orchestrator,
                      parameters,
                      [&](const OverscaledTileID& id) {
                          return shading::multiply(light.light, tileToMercator(id, light.perMetre));
                      });
        });
        bakedFrame = frame;
        lastSunBake = parameters.timePoint;
        drawn.sun++;
        context.renderingStats().numShadingMapsDrawn++;
    }
    if (lights && drawLights) {
        const auto overhead = lights->overhead;
        inPass(context, parameters, *lamps.texture, "shading lights", Color{0, 0, 0, 0}, std::nullopt, [&] {
            if (options && options->facades) {
                drawCasts(
                    static_cast<int>(RenderFillExtrusionLayer::CastPass::Lit),
                    orchestrator,
                    parameters,
                    [&](const OverscaledTileID& id) { return shading::multiply(overhead, tileToMercator(id, 0)); });
            }
            for (ShadingCaster& caster : casters) caster.drawLights(orchestrator, parameters, overhead);
        });
        blur(orchestrator, parameters, lamps.texture->getTexture(), lit, lightsBlur, lights->sigma);
        bakedLights = lights;
        lastOverheadBake = parameters.timePoint;
        drawn.lights++;
        context.renderingStats().numShadingMapsDrawn++;
    }

    parameters.pass = savedPass;
    parameters.depthRangeSize = savedRange;
    parameters.scissorRect = savedScissor;
}

void RenderShading::drawGround(PaintParameters& parameters) {
    if (!ground || !shadesGround() || parameters.terrain || !groundRegion) return;
    ground->draw(parameters);
}

} // namespace mln
