#include <mln/renderer/layers/symbol_layer_tweaker.hpp>

#include <mln/gfx/context.hpp>
#include <mln/gfx/drawable.hpp>
#include <mln/gfx/renderable.hpp>
#include <mln/gfx/renderer_backend.hpp>
#include <mln/gfx/symbol_drawable_data.hpp>
#include <mln/layout/symbol_projection.hpp>
#include <mln/map/mercator_projection.hpp>
#include <mln/renderer/buckets/symbol_bucket.hpp>
#include <mln/renderer/layer_group.hpp>
#include <mln/renderer/layers/render_symbol_layer.hpp>
#include <mln/renderer/paint_parameters.hpp>
#include <mln/renderer/paint_property_binder.hpp>
#include <mln/renderer/layers/render_symbol_layer.hpp>
#include <mln/renderer/render_terrain.hpp>
#include <mln/renderer/render_tile.hpp>
#include <mln/renderer/render_tree.hpp>
#include <mln/shaders/shader_program_base.hpp>
#include <mln/shaders/symbol_layer_ubo.hpp>
#include <mln/style/layers/symbol_layer_properties.hpp>
#include <mln/util/convert.hpp>
#include <mln/util/math.hpp>
#include <mln/util/std.hpp>

#if MLN_RENDER_BACKEND_METAL
#include <mln/shaders/mtl/symbol.hpp>
#endif // MLN_RENDER_BACKEND_METAL

namespace mln {

using namespace style;
using namespace shaders;

namespace {

Size getTexSize(const gfx::Drawable& drawable, const size_t texId) {
    if (const auto& tex = drawable.getTexture(texId)) {
        return tex->getSize();
    }
    return {0, 0};
}

std::array<float, 2> toArray(const Size& s) {
    return util::cast<float>(std::array<uint32_t, 2>{s.width, s.height});
}

template <typename TText, typename TIcon>
const auto& getProperty(const SymbolBucket::PaintProperties& paintProps, bool isText) {
    return isText ? paintProps.textBinders.get<TText>() : paintProps.iconBinders.get<TIcon>();
}

template <typename TText, typename TIcon, std::size_t N>
auto getInterpFactor(const SymbolBucket::PaintProperties& paintProps, bool isText, float currentZoom) {
    return std::get<N>(getProperty<TText, TIcon>(paintProps, isText)->interpolationFactor(currentZoom));
}

} // namespace

void SymbolLayerTweaker::execute(LayerGroupBase& layerGroup, const PaintParameters& parameters) {
    if (layerGroup.empty()) {
        return;
    }

    auto& context = parameters.context;
    const auto& state = parameters.state;
    const auto& symbolLayerProperties = static_cast<const SymbolLayerProperties&>(*evaluatedProperties);
    const auto& evaluated = symbolLayerProperties.evaluated;

#if !defined(NDEBUG)
    const auto label = layerGroup.getName() + "-update-uniforms";
    const auto debugGroup = parameters.encoder->createDebugGroup(label.c_str());
#endif

    const auto zoom = static_cast<float>(state.getZoom());

    const bool anchorOffsetIsMap = symbolLayerProperties.layerImpl().layout.get<SymbolAnchorOffsetAlignment>().match(
                                       [](const Undefined&) { return SymbolAnchorOffsetAlignment::defaultValue(); },
                                       [](const SymbolAnchorOffsetAlignmentType& value) { return value; },
                                       [&](const PropertyExpression<SymbolAnchorOffsetAlignmentType>& expression) {
                                           return expression.evaluate(zoom);
                                       }) == SymbolAnchorOffsetAlignmentType::Map;
    if (anchorOffsetIsMap != lastAnchorOffsetIsMap) {
        lastAnchorOffsetIsMap = anchorOffsetIsMap;
        propertiesUpdated = true;
    }

    if (!evaluatedPropsUniformBuffer || propertiesUpdated) {
        const SymbolEvaluatedPropsUBO propsUBO = {.text_fill_color = constOrDefault<TextColor>(evaluated),
                                                  .text_halo_color = constOrDefault<TextHaloColor>(evaluated),
                                                  .text_opacity = constOrDefault<TextOpacity>(evaluated),
                                                  .text_halo_width = constOrDefault<TextHaloWidth>(evaluated),
                                                  .text_halo_blur = constOrDefault<TextHaloBlur>(evaluated),
                                                  .anchor_offset_is_map = anchorOffsetIsMap,

                                                  .icon_fill_color = constOrDefault<IconColor>(evaluated),
                                                  .icon_halo_color = constOrDefault<IconHaloColor>(evaluated),
                                                  .icon_opacity = constOrDefault<IconOpacity>(evaluated),
                                                  .icon_halo_width = constOrDefault<IconHaloWidth>(evaluated),
                                                  .icon_halo_blur = constOrDefault<IconHaloBlur>(evaluated),
                                                  .horizon_fade = symbolLayerProperties.baseImpl->metadata.horizonFade};
        context.emplaceOrUpdateUniformBuffer(evaluatedPropsUniformBuffer, &propsUBO);
        propertiesUpdated = false;
    }
    auto& layerUniforms = layerGroup.mutableUniformBuffers();
    layerUniforms.set(idSymbolEvaluatedPropsUBO, evaluatedPropsUniformBuffer);

#if MLN_UBO_CONSOLIDATION
    int i = 0;
    std::vector<SymbolDrawableUBO> drawableUBOVector(layerGroup.getDrawableCount());
    std::vector<SymbolTilePropsUBO> tilePropsUBOVector(layerGroup.getDrawableCount());
    std::vector<ProjectionUBO> projectionUBOVector(layerGroup.getDrawableCount());
#endif

    const auto camDist = state.getCameraToCenterDistance();
    // A decal is paint on the map: no perspective boost, so it shrinks with distance as the map does
    const bool isDecal = symbolLayerProperties.baseImpl->metadata.decal;
    // The terrain's distance haze in this view, for symbols over ground it has taken.
    const RenderTerrain::Haze haze = parameters.terrain && parameters.terrain->isEnabled()
                                         ? parameters.terrain->getHaze(state)
                                         : RenderTerrain::Haze{};
    const auto screenSpaceProp = symbolLayerProperties.layerImpl().layout.get<SymbolScreenSpace>();
    const auto isScreenSpace = screenSpaceProp.isConstant() ? screenSpaceProp.asConstant()
                                                            : SymbolScreenSpace::defaultValue();

    const auto pitchedScale = static_cast<float>(state.getProjection().circleRadiusCorrection(state));
    const auto currentZoom = static_cast<float>(parameters.state.getZoom());
    const bool terrainEnabled = parameters.terrain && parameters.terrain->isEnabled();
    const auto placeholderDEM = parameters.terrain ? parameters.terrain->getPlaceholderDEMTexture(context) : nullptr;
    const auto depthTex = parameters.terrain ? parameters.terrain->getDepthTexture(context) : nullptr;
    const auto demUnpack = parameters.terrain ? parameters.terrain->getDEMUnpackVector()
                                              : std::array<float, 4>{{0, 0, 0, 0}};
    const float demExaggeration = parameters.terrain ? parameters.terrain->getExaggeration() : 0.0f;
    const float pitchGammaScale = static_cast<float>(std::cos(state.getPitch())) * camDist;

    // Many sorted symbol drawables share one tile, bucket, and symbol type; cache per-tile work and share UBOs.
    struct SharedTileKey {
        UnwrappedTileID tileID;
        const SymbolBucket* bucket;
        bool isText;
        bool isOffset;
        bool bucketVariablePlacement;
        style::AlignmentType pitchAlignment;
        style::AlignmentType rotationAlignment;
        style::SymbolPlacementType placement;
        style::IconTextFitType textFit;
        Size texSize;
        Size texSizeIcon;

        bool operator==(const SharedTileKey&) const = default;
    };
    struct SharedTileKeyHash {
        std::size_t operator()(const SharedTileKey& k) const noexcept {
            std::size_t seed = std::hash<UnwrappedTileID>{}(k.tileID);
            util::hash_combine(seed, reinterpret_cast<std::uintptr_t>(k.bucket));
            util::hash_combine(seed,
                               (static_cast<std::size_t>(k.isText) << 0) |
                                   (static_cast<std::size_t>(k.isOffset) << 1) |
                                   (static_cast<std::size_t>(k.bucketVariablePlacement) << 2) |
                                   (static_cast<std::size_t>(k.pitchAlignment) << 4) |
                                   (static_cast<std::size_t>(k.rotationAlignment) << 8) |
                                   (static_cast<std::size_t>(k.placement) << 12) |
                                   (static_cast<std::size_t>(k.textFit) << 16));
            util::hash_combine(seed, k.texSize.width);
            util::hash_combine(seed, k.texSize.height);
            util::hash_combine(seed, k.texSizeIcon.width);
            util::hash_combine(seed, k.texSizeIcon.height);
            return seed;
        }
    };
    struct SharedTileEntry {
#if MLN_UBO_CONSOLIDATION
        ProjectionUBO projectionUBO;
        SymbolDrawableUBO drawableUBO;
#else
        gfx::UniformBufferPtr projectionBuffer;
        gfx::UniformBufferPtr drawableBuffer;
#endif
        gfx::Texture2DPtr demTexture;
    };
    unordered_map<SharedTileKey, SharedTileEntry, SharedTileKeyHash> sharedCache;
    unordered_map<UnwrappedTileID, std::optional<RenderTerrain::TerrainData>> terrainCache;

    visitLayerGroupDrawables(layerGroup, [&](gfx::Drawable& drawable) {
        if (!drawable.getEnabled() || !drawable.getTileID() || !drawable.getData()) {
            return;
        }

        const auto tileID = drawable.getTileID()->toUnwrapped();
        const auto& symbolData = static_cast<gfx::SymbolDrawableData&>(*drawable.getData());
        const auto isText = (symbolData.symbolType == SymbolType::Text);

        const auto* textBinders = isText ? static_cast<SymbolTextBinders*>(drawable.getBinders()) : nullptr;
        const auto* iconBinders = isText ? nullptr : static_cast<SymbolIconBinders*>(drawable.getBinders());

        const auto* bucket = static_cast<const SymbolBucket*>(drawable.getBucket().get());
        const auto* tile = drawable.getRenderTile();
        if (!bucket || !tile || (!textBinders && !iconBinders)) {
            assert(false);
            return;
        }

        const float gammaScale = (symbolData.pitchAlignment == AlignmentType::Map ? pitchGammaScale : 1.0f);
        const Size texSize = getTexSize(drawable, idSymbolImageTexture);
        const Size texSizeIcon = getTexSize(drawable, idSymbolImageIconTexture);
        const SharedTileKey cacheKey{
            .tileID = tileID,
            .bucket = bucket,
            .isText = isText,
            .isOffset = symbolData.isOffset,
            .bucketVariablePlacement = symbolData.bucketVariablePlacement,
            .pitchAlignment = symbolData.pitchAlignment,
            .rotationAlignment = symbolData.rotationAlignment,
            .placement = symbolData.placement,
            .textFit = symbolData.textFit,
            .texSize = texSize,
            .texSizeIcon = texSizeIcon,
        };

        auto [cachedIt, inserted] = sharedCache.try_emplace(cacheKey);
        if (inserted) {
            const auto& paintProperties = bucket->paintProperties.at(id);

            const auto translate = isText ? evaluated.get<style::TextTranslate>()
                                          : evaluated.get<style::IconTranslate>();
            const auto anchor = isText ? evaluated.get<style::TextTranslateAnchor>()
                                       : evaluated.get<style::IconTranslateAnchor>();

            ProjectionData projection;
            const bool globe = state.isGlobeRendering() && !isScreenSpace;

            if (isScreenSpace) {
                mat4 screenMatrix;
                matrix::ortho(screenMatrix, 0, util::EXTENT, -util::EXTENT, 0, 0, 1);
                matrix::translate(screenMatrix, screenMatrix, 0, -util::EXTENT, 0);
                matrix::translate(screenMatrix, screenMatrix, translate[0], translate[1], 0);
                projection = MercatorProjection().getProjectionData(parameters.state, tileID, screenMatrix);
            } else {
                constexpr bool nearClipped = false;
                constexpr bool inViewportPixelUnits = false;
                projection = globe ? getProjectionData(tileID,
                                                       parameters,
                                                       {0.f, 0.f},
                                                       anchor,
                                                       nearClipped,
                                                       inViewportPixelUnits,
                                                       drawable)
                                   : getProjectionData(tileID,
                                                       parameters,
                                                       translate,
                                                       anchor,
                                                       nearClipped,
                                                       inViewportPixelUnits,
                                                       drawable,
                                                       /*aligned=*/false,
                                                       /*renderToTerrain=*/false);
            }
            const std::array<float, 2> tileTranslation = isScreenSpace || !globe
                                                             ? std::array<float, 2>{0.f, 0.f}
                                                             : RenderTile::tileUnitTranslation(
                                                                   tileID, translate, anchor, state);
            projection.translate = {};
            const auto& matrix = projection.fallbackMatrix;
            const auto projectionUBO = toProjectionUBO(projection);

            const float pixelsToTileUnits = tileID.pixelsToTileUnits(1.f, currentZoom);
            const bool pitchWithMap = symbolData.pitchAlignment == style::AlignmentType::Map;
            const bool rotateWithMap = symbolData.rotationAlignment == style::AlignmentType::Map;
            const bool alongLine = symbolData.placement != SymbolPlacementType::Point &&
                                   symbolData.rotationAlignment == AlignmentType::Map;
            const bool hasVariablePlacement = symbolData.bucketVariablePlacement &&
                                              (isText || symbolData.textFit != IconTextFitType::None);
            const mat4 labelPlaneMatrix = (alongLine || hasVariablePlacement) ? matrix::identity4()
                                          : globe
                                              ? getLabelPlaneMatrix(pitchWithMap, rotateWithMap, state, pixelsToTileUnits)
                                              : getLabelPlaneMatrix(
                                                    matrix, pitchWithMap, rotateWithMap, state, pixelsToTileUnits);
            const mat4 glCoordMatrix = globe ? getGlCoordMatrix(pitchWithMap, rotateWithMap, state, pixelsToTileUnits)
                                             : getGlCoordMatrix(
                                                   matrix, pitchWithMap, rotateWithMap, state, pixelsToTileUnits);

            const bool rotateInShader = rotateWithMap && !pitchWithMap && !alongLine;

            const auto& sizeBinder = isText ? bucket->textSizeBinder : bucket->iconSizeBinder;
            const auto size = sizeBinder->evaluateForZoom(currentZoom);

            std::optional<RenderTerrain::TerrainData> terrainData;
            if (terrainEnabled) {
                auto [tIt, tNew] = terrainCache.try_emplace(tileID);
                if (tNew) {
                    tIt->second = parameters.terrain->getTerrainData(tileID);
                }
                terrainData = tIt->second;
            }
            cachedIt->second.demTexture = terrainData ? terrainData->demTexture : placeholderDEM;

            const SymbolDrawableUBO drawableUBO = {
                .matrix = util::cast<float>(matrix),
                .label_plane_matrix = util::cast<float>(labelPlaneMatrix),
                .coord_matrix = util::cast<float>(glCoordMatrix),

                .texsize = toArray(texSize),
                .texsize_icon = toArray(texSizeIcon),

                .is_text_prop = isText,
                .rotate_symbol = rotateInShader,
                .pitch_with_map = pitchWithMap,
                .is_size_zoom_constant = size.isZoomConstant,
                .is_size_feature_constant = size.isFeatureConstant,
                .is_offset = symbolData.isOffset || isDecal,

                .size_t = size.sizeT,
                .size = size.size,

                .fill_color_t = getInterpFactor<TextColor, IconColor, 0>(paintProperties, isText, zoom),
                .halo_color_t = getInterpFactor<TextHaloColor, IconHaloColor, 0>(paintProperties, isText, zoom),
                .opacity_t = getInterpFactor<TextOpacity, IconOpacity, 0>(paintProperties, isText, zoom),
                .halo_width_t = getInterpFactor<TextHaloWidth, IconHaloWidth, 0>(paintProperties, isText, zoom),
                .halo_blur_t = getInterpFactor<TextHaloBlur, IconHaloBlur, 0>(paintProperties, isText, zoom),
                .haze_alpha = haze.color.a,
                .haze_ramp = haze.ramp,

                .dem_coords = terrainData ? terrainData->demCoords : std::array<float, 4>{{0, 0, 0, 0}},
                .dem_unpack = demUnpack,
                .dem_dim = terrainData ? terrainData->demDim : 0.0f,
                .dem_exaggeration = demExaggeration,
                .dem_enabled = terrainData ? 1.0f : 0.0f,
                .depth_enabled = (terrainEnabled && RenderTerrain::needsDepthOcclusion(state.getPitch())) ? 1.0f : 0.0f,

                .is_along_line = alongLine,
                .is_variable_anchor = hasVariablePlacement,
                .pitched_scale = pitchedScale,
                .pad1 = 0,
                .translation = tileTranslation,
                .pad2 = 0,
                .pad3 = 0,
            };

#if MLN_UBO_CONSOLIDATION
            cachedIt->second.projectionUBO = projectionUBO;
            cachedIt->second.drawableUBO = drawableUBO;
#else
            auto& drawableUniforms = drawable.mutableUniformBuffers();
            drawableUniforms.createOrUpdate(idProjectionUBO, &projectionUBO, context);
            drawableUniforms.createOrUpdate(idSymbolDrawableUBO, &drawableUBO, context);
            cachedIt->second.projectionBuffer = drawableUniforms.get(idProjectionUBO);
            cachedIt->second.drawableBuffer = drawableUniforms.get(idSymbolDrawableUBO);
#endif
        } else {
#if !MLN_UBO_CONSOLIDATION
            auto& drawableUniforms = drawable.mutableUniformBuffers();
            drawableUniforms.set(idProjectionUBO, cachedIt->second.projectionBuffer);
            drawableUniforms.set(idSymbolDrawableUBO, cachedIt->second.drawableBuffer);
#endif
        }

        if (parameters.terrain) {
            drawable.setTexture(cachedIt->second.demTexture, idSymbolDEMTexture);
            drawable.setTexture(depthTex, idSymbolDepthTexture);
        }

        drawable.setEnableDepth(!terrainEnabled);

#if MLN_UBO_CONSOLIDATION
        projectionUBOVector[i] = cachedIt->second.projectionUBO;
        drawableUBOVector[i] = cachedIt->second.drawableUBO;
        tilePropsUBOVector[i] = {
            .is_text = isText,
            .is_halo = symbolData.isHalo,
            .gamma_scale = gammaScale,
            .pad1 = 0,
        };
        drawable.setUBOIndex(i++);
#else
        const std::size_t slotIdx = (isText ? 4u : 0u) | (symbolData.isHalo ? 2u : 0u) |
                                    (symbolData.pitchAlignment == AlignmentType::Map ? 1u : 0u);
        auto& slot = tilePropsSlots[slotIdx];
        if (!slot.buffer || slot.gammaScale != gammaScale) {
            const SymbolTilePropsUBO tilePropsUBO = {
                .is_text = isText,
                .is_halo = symbolData.isHalo,
                .gamma_scale = gammaScale,
                .pad1 = 0,
            };
            context.emplaceOrUpdateUniformBuffer(slot.buffer, &tilePropsUBO);
            slot.gammaScale = gammaScale;
        }
        drawable.mutableUniformBuffers().set(idSymbolTilePropsUBO, slot.buffer);
#endif
    });

#if MLN_UBO_CONSOLIDATION
    const size_t drawableUBOVectorSize = sizeof(SymbolDrawableUBO) * drawableUBOVector.size();
    if (!drawableUniformBuffer || drawableUniformBuffer->getSize() < drawableUBOVectorSize) {
        drawableUniformBuffer = context.createUniformBuffer(
            drawableUBOVector.data(), drawableUBOVectorSize, false, true);
    } else {
        drawableUniformBuffer->update(drawableUBOVector.data(), drawableUBOVectorSize);
    }

    const size_t tilePropsUBOVectorSize = sizeof(SymbolTilePropsUBO) * tilePropsUBOVector.size();
    if (!tilePropsUniformBuffer || tilePropsUniformBuffer->getSize() < tilePropsUBOVectorSize) {
        tilePropsUniformBuffer = context.createUniformBuffer(
            tilePropsUBOVector.data(), tilePropsUBOVectorSize, false, true);
    } else {
        tilePropsUniformBuffer->update(tilePropsUBOVector.data(), tilePropsUBOVectorSize);
    }

    layerUniforms.set(idSymbolDrawableUBO, drawableUniformBuffer);
    layerUniforms.set(idSymbolTilePropsUBO, tilePropsUniformBuffer);
    uploadProjectionUBOs(layerUniforms, projectionUBOVector, context);
#endif
}

} // namespace mln
