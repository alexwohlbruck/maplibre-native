#include <mln/renderer/layers/render_line_layer.hpp>

#include <mln/geometry/feature_index.hpp>
#include <mln/geometry/line_atlas.hpp>
#include <mln/gfx/cull_face_mode.hpp>
#include <mln/gfx/drawable_atlases_tweaker.hpp>
#include <mln/gfx/drawable_builder.hpp>
#include <mln/gfx/line_drawable_data.hpp>
#include <mln/gfx/shader_registry.hpp>
#include <mln/map/tile_projector.hpp>
#include <mln/renderer/buckets/line_bucket.hpp>
#include <mln/renderer/image_manager.hpp>
#include <mln/renderer/layer_group.hpp>
#include <mln/renderer/layers/line_layer_tweaker.hpp>
#include <mln/renderer/paint_parameters.hpp>
#include <mln/renderer/render_source.hpp>
#include <mln/renderer/render_terrain.hpp>
#include <mln/renderer/render_tile.hpp>
#include <mln/renderer/render_tree.hpp>
#include <mln/renderer/tile_render_data.hpp>
#include <mln/renderer/update_parameters.hpp>
#include <mln/renderer/upload_parameters.hpp>
#include <mln/shaders/line_layer_ubo.hpp>
#include <mln/shaders/shader_program_base.hpp>
#include <mln/style/expression/image.hpp>
#include <mln/style/layers/line_layer_impl.hpp>
#include <mln/tile/geometry_tile.hpp>
#include <mln/tile/tile.hpp>
#include <mln/util/convert.hpp>
#include <mln/util/intersection_tests.hpp>
#include <mln/util/hash.hpp>
#include <mln/util/logging.hpp>
#include <mln/util/math.hpp>

namespace mln {

using namespace style;
using namespace shaders;

namespace {

inline const LineLayer::Impl& impl_cast(const Immutable<style::Layer::Impl>& impl) {
    assert(impl->getTypeInfo() == LineLayer::Impl::staticTypeInfo());
    return static_cast<const LineLayer::Impl&>(*impl);
}

const auto posNormalAttribName = "a_pos_normal";

} // namespace

RenderLineLayer::RenderLineLayer(Immutable<style::LineLayer::Impl> _impl)
    : RenderLayer(makeMutable<LineLayerProperties>(std::move(_impl))),
      unevaluated(impl_cast(baseImpl).paint.untransitioned()),
      // 4096 steps along the line: at 256 a sharp stop on a long line (a route drawn so far)
      // snapped to steps of 1/256 of its length - 160 m on a 40 km day.
      colorRamp(std::make_shared<PremultipliedImage>(Size(4096, 1))) {
    styleDependencies = unevaluated.getDependencies();
}

RenderLineLayer::~RenderLineLayer() = default;

void RenderLineLayer::transition(const TransitionParameters& parameters) {
    unevaluated = impl_cast(baseImpl).paint.transitioned(parameters, std::move(unevaluated));
    styleDependencies = unevaluated.getDependencies();
    updateColorRamp();

#if MLN_RENDER_BACKEND_METAL
    if (auto* tweaker = static_cast<LineLayerTweaker*>(layerTweaker.get())) {
        tweaker->updateGPUExpressions(unevaluated, parameters.now);
    }
#endif // MLN_RENDER_BACKEND_METAL
}

void RenderLineLayer::evaluate(const PropertyEvaluationParameters& parameters) {
    if (colorRampGlobalState != parameters.globalState) {
        const auto& rampValue = unevaluated.get<LineGradient>().getValue();
        const bool rampAffected = (rampValue.getDependencies() & style::expression::Dependency::GlobalState) &&
                                  style::expression::globalStateRefsIntersect(rampValue.getGlobalStateRefs(),
                                                                              parameters.changedGlobalStateKeys.get());
        colorRampGlobalState = parameters.globalState;
        if (rampAffected) {
            updateColorRamp();
        }
    }

    const auto previousProperties = staticImmutableCast<LineLayerProperties>(evaluatedProperties);
    auto properties = makeMutable<LineLayerProperties>(staticImmutableCast<LineLayer::Impl>(baseImpl),
                                                       parameters.getCrossfadeParameters(),
                                                       unevaluated.evaluate(parameters, previousProperties->evaluated));
    auto& evaluated = properties->evaluated;

    passes = (evaluated.get<style::LineOpacity>().constantOr(1.0) > 0 &&
              evaluated.get<style::LineColor>().constantOr(Color::black()).a > 0 &&
              evaluated.get<style::LineWidth>().constantOr(1.0) > 0)
                 ? RenderPass::Translucent
                 : RenderPass::None;
    properties->renderPasses = mln::underlying_type(passes);
    const bool zeroOpacity =
        evaluated.get<style::LineOpacity>().constantOr(1.0f) <= 0.0f &&
        !(unevaluated.get<style::LineOpacity>().getValue().getDependencies() & style::expression::Dependency::Zoom);
    const bool zeroWidth =
        evaluated.get<style::LineWidth>().constantOr(1.0f) <= 0.0f &&
        !(unevaluated.get<style::LineWidth>().getValue().getDependencies() & style::expression::Dependency::Zoom);
    properties->skipBucketGeometry = passes == RenderPass::None && !hasTransition() && (zeroOpacity || zeroWidth);
    evaluatedProperties = std::move(properties);

    if (auto* tweaker = static_cast<LineLayerTweaker*>(layerTweaker.get())) {
        tweaker->updateProperties(evaluatedProperties);
#if MLN_RENDER_BACKEND_METAL
        tweaker->updateGPUExpressions(unevaluated, parameters.now);
#endif // MLN_RENDER_BACKEND_METAL
    }
}

bool RenderLineLayer::hasTransition() const {
    return unevaluated.hasTransition();
}

bool RenderLineLayer::hasCrossfade() const {
    return getCrossfade<LineLayerProperties>(evaluatedProperties).t != 1;
}

void RenderLineLayer::prepare(const LayerPrepareParameters& params) {
    RenderLayer::prepare(params);
    tileFades->update(renderTiles, *baseImpl, params);
    for (const RenderTile& tile : *renderTiles) {
        const LayerRenderData* renderData = tile.getLayerRenderData(*baseImpl);
        if (!renderData) continue;

        const auto& evaluated = getEvaluated<LineLayerProperties>(renderData->layerProperties);
        if (evaluated.get<LineDasharray>().from.empty()) continue;

        const auto& bucket = static_cast<const LineBucket&>(*renderData->bucket);
        const LinePatternCap cap = bucket.layout.get<LineCap>() == LineCapType::Round ? LinePatternCap::Round
                                                                                      : LinePatternCap::Square;
        // Ensures that the dash data gets added to the atlas.
        params.lineAtlas.getDashPatternTexture(
            evaluated.get<LineDasharray>().from, evaluated.get<LineDasharray>().to, cap);
    }
}

namespace {

GeometryCollection offsetLine(const GeometryCollection& rings, double offset) {
    assert(offset != 0.0f);
    assert(!rings.empty());

    GeometryCollection newRings;
    newRings.reserve(rings.size());

    const Point<double> zero(0, 0);
    for (const auto& ring : rings) {
        newRings.emplace_back();
        auto& newRing = newRings.back();
        newRing.reserve(ring.size());

        for (auto i = ring.begin(); i != ring.end(); ++i) {
            auto& p = *i;

            Point<double> aToB = i == ring.begin() ? zero : util::perp(util::unit(convertPoint<double>(p - *(i - 1))));
            // At the last vertex, use the incoming normal so the endpoint receives the full offset.
            Point<double> bToC = i + 1 == ring.end() ? aToB
                                                     : util::perp(util::unit(convertPoint<double>(*(i + 1) - p)));
            Point<double> extrude = util::unit(aToB + bToC);

            const double cosHalfAngle = extrude.x * bToC.x + extrude.y * bToC.y;
            extrude *= (cosHalfAngle != 0) ? (1.0 / cosHalfAngle) : 0;

            newRing.emplace_back(convertPoint<int16_t>(extrude * offset) + p);
        }
    }

    return newRings;
}

} // namespace

void RenderLineLayer::captureRenderedFeatures(const LineBucket& bucket,
                                              const RenderTile& tile,
                                              const LineBinders& binders,
                                              const style::LinePaintProperties::PossiblyEvaluated& evaluated,
                                              const TransformState& state,
                                              const TransformParameters& transformParams) {
    const auto& tileID = tile.getOverscaledTileID();

    const bool alphaIsConstant = evaluated.template get<LineOpacity>().isConstant();
    const auto& alphaBinder = binders.template get<LineOpacity>();
    if (alphaIsConstant && std::get<0>(alphaBinder->uniformValue(evaluated.get<LineOpacity>())) == 0) {
        return;
    }

    const bool colorIsConstant = evaluated.template get<LineColor>().isConstant();
    const auto& colorBinder = binders.template get<LineColor>();
    if (colorIsConstant && std::get<0>(colorBinder->uniformValue(evaluated.get<LineColor>())).a == 0) {
        return;
    }

    constexpr bool inViewportPixelUnits = false; // from RenderTile::translatedMatrix
    constexpr bool nearClipped = false;
    constexpr bool aligned = false;
    const auto translation = evaluated.get<LineTranslate>();
    const auto translationAnchor = evaluated.get<LineTranslateAnchor>();
    const std::optional<mln::Point<double>> origin = std::nullopt;
    const auto zoomFraction = state.getZoomFraction();
    std::optional<mat4> tileMatrix;
    // On the globe the tile's projection stands in for the tile matrix, and takes the translation in tile units.
    const auto projector = state.isGlobeRendering() ? std::make_optional<TileProjector>(state, tileID.toUnwrapped())
                                                    : std::nullopt;
    const auto tileTranslation = RenderTile::tileUnitTranslation(
        tileID.toUnwrapped(), translation, translationAnchor, state);

    const auto& features = bucket.getRetainedFeatures();
    stats.renderedFeatures.reserve(features.size());

    for (std::size_t i = 0; i < features.size(); ++i) {
        const auto& featureEntry = features[i];
        const auto& featureID = featureEntry.featureId;
        assert(!featureID.empty());

        // Consider only the value for the first vertex of this feature, for now.
        const auto vertexOffset = featureEntry.vertexOffset;

        if (!alphaIsConstant) {
            const auto& [vertex] = alphaBinder->getVertexValue(vertexOffset);
            if (mln::util::interpolate(vertex.a1[0], vertex.a1[1], zoomFraction) == 0) {
                continue;
            }
        }
        if (!colorIsConstant) {
            const auto& [vertex] = colorBinder->getVertexValue(vertexOffset);
            if (unpack_mix_alpha(vertex.a1, zoomFraction) == 0) {
                continue;
            }
        }

        // Compute the tile matrix once
        if (!projector && !tileMatrix.has_value()) {
            tileMatrix = LayerTweaker::getTileMatrix(tileID.toUnwrapped(),
                                                     state,
                                                     transformParams,
                                                     translation,
                                                     translationAnchor,
                                                     origin,
                                                     nearClipped,
                                                     inViewportPixelUnits,
                                                     aligned);
        }

        const auto getVertex = [&bucket, vertexOffset](std::size_t vi) {
            // Not considering line width yet
            const auto& vertex = bucket.vertices.at(vertexOffset + vi).a1;
            return vec3{vertex[0] / 2.0, vertex[1] / 2.0, 0};
        };

        if (const auto bound = projector ? computeFeatureNDCBound(
                                               featureEntry.vertexCount, *projector, tileTranslation, getVertex)
                                         : computeFeatureNDCBound(featureEntry.vertexCount, *tileMatrix, getVertex)) {
            stats.addRenderedFeature(featureID, *bound, {tileID});
        }
    }
}

bool RenderLineLayer::queryIntersectsFeature(const GeometryCoordinates& queryGeometry,
                                             const GeometryTileFeature& feature,
                                             const float zoom,
                                             const TransformState& transformState,
                                             const float pixelsToTileUnits,
                                             const TileProjector&,
                                             const FeatureState& featureState) const {
    const auto& evaluated = static_cast<const LineLayerProperties&>(*evaluatedProperties).evaluated;
    // Translate query geometry
    auto translatedQueryGeometry = FeatureIndex::translateQueryGeometry(queryGeometry,
                                                                        evaluated.get<style::LineTranslate>(),
                                                                        evaluated.get<style::LineTranslateAnchor>(),
                                                                        static_cast<float>(transformState.getBearing()),
                                                                        pixelsToTileUnits);

    // Evaluate function
    auto offset = evaluated.get<style::LineOffset>().evaluate(
                      feature, zoom, featureState, style::LineOffset::defaultValue()) *
                  pixelsToTileUnits;
    // Test intersection
    const auto halfWidth = static_cast<float>(getLineWidth(feature, zoom, featureState) / 2.0 * pixelsToTileUnits);

    // Apply offset to geometry
    if (offset != 0.0f && !feature.getGeometries().empty()) {
        return util::polygonIntersectsBufferedMultiLine(
            translatedQueryGeometry.value_or(queryGeometry), offsetLine(feature.getGeometries(), offset), halfWidth);
    }

    return util::polygonIntersectsBufferedMultiLine(
        translatedQueryGeometry.value_or(queryGeometry), feature.getGeometries(), halfWidth);
}

void RenderLineLayer::updateColorRamp() {
    const style::ColorRampPropertyValue colorValue = unevaluated.get<LineGradient>().getValue();
    if (!colorRamp || !applyColorRamp(colorValue, *colorRamp, colorRampGlobalState.get())) {
        return;
    }

    if (colorRampTexture2D) {
        // Update the ramp in place: every gradient drawable shares this texture, so a fresh image
        // is picked up on its next upload. Dropping the texture and clearing the drawables, as
        // this used to, left an animated gradient (a route revealed progress by progress) with
        // no line at all until each tile rebuilt - and over terrain, drape targets baked blank.
        colorRampTexture2D->setImage(std::make_shared<PremultipliedImage>(colorRamp->clone()));
    }
    // Drapes over terrain bake this layer into cached textures; a new ramp must re-bake them.
    ++styleRevision;
}

std::size_t RenderLineLayer::drawableStructure() const {
    const auto& evaluated = static_cast<const LineLayerProperties&>(*evaluatedProperties).evaluated;
    std::size_t key = 0;
    util::hash_combine(key, evaluated.get<LineDasharray>().from.empty());
    util::hash_combine(key, unevaluated.get<LineGradient>().getValue().isUndefined());
    util::hash_combine(key, unevaluated.get<LinePattern>().isUndefined());
    util::hash_combine(key, evaluated.get<LineColor>().isConstant());
    util::hash_combine(key, evaluated.get<LineBlur>().isConstant());
    util::hash_combine(key, evaluated.get<LineOpacity>().isConstant());
    util::hash_combine(key, evaluated.get<LineGapWidth>().isConstant());
    util::hash_combine(key, evaluated.get<LineOffset>().isConstant());
    util::hash_combine(key, evaluated.get<LineWidth>().isConstant());
    util::hash_combine(key, evaluated.get<LineFloorWidth>().isConstant());
    util::hash_combine(key, evaluated.get<LinePattern>().isConstant());
    return key;
}

float RenderLineLayer::getLineWidth(const GeometryTileFeature& feature,
                                    const float zoom,
                                    const FeatureState& featureState) const {
    const auto& evaluated = static_cast<const LineLayerProperties&>(*evaluatedProperties).evaluated;
    float lineWidth = evaluated.get<style::LineWidth>().evaluate(
        feature, zoom, featureState, style::LineWidth::defaultValue());
    float gapWidth = evaluated.get<style::LineGapWidth>().evaluate(
        feature, zoom, featureState, style::LineGapWidth::defaultValue());
    if (gapWidth) {
        return gapWidth + 2 * lineWidth;
    } else {
        return lineWidth;
    }
}

namespace {

inline void setSegments(std::unique_ptr<gfx::DrawableBuilder>& builder, const LineBucket& bucket) {
    builder->setSegments(gfx::Triangles(), bucket.sharedTriangles, bucket.segments.data(), bucket.segments.size());
}

} // namespace

void RenderLineLayer::update(gfx::ShaderRegistry& shaders,
                             gfx::Context& context,
                             const TransformState& state,
                             const std::shared_ptr<UpdateParameters>& parameters,
                             [[maybe_unused]] const PaintParameters& paintParameters,
                             const RenderTree& renderTree,
                             UniqueChangeRequestVec& changes) {
    updateProjectionVariant(state);
    stats.renderedFeatures.clear();

    if (!renderTiles || renderTiles->empty()) {
        removeAllDrawables();
        return;
    }

    // Set up a layer group
    if (!layerGroup) {
        if (auto layerGroup_ = context.createTileLayerGroup(layerIndex, /*initialCapacity=*/64, getID(), true)) {
            setLayerGroup(std::move(layerGroup_), changes);
        } else {
            return;
        }
    }
    auto* tileLayerGroup = static_cast<TileLayerGroup*>(layerGroup.get());

    const std::size_t structure = drawableStructure();
    if (!layerTweaker) {
        auto tweaker = std::make_shared<LineLayerTweaker>(getID(), evaluatedProperties, tileFades);
        tweaker->structure = structure;
#if MLN_RENDER_BACKEND_METAL
        tweaker->updateGPUExpressions(unevaluated, parameters->timePoint);
#endif // MLN_RENDER_BACKEND_METAL

        layerTweaker = std::move(tweaker);
        layerGroup->addLayerTweaker(layerTweaker);
    }

    const RenderPass renderPass = static_cast<RenderPass>(evaluatedProperties->renderPasses &
                                                          ~mln::underlying_type(RenderPass::Opaque));

    // With terrain on, a line with an elevation profile is drawn in 3D rather than draped: underground where it
    // stands in the style, and over the ground once every 3D layer is in the depth buffer (RenderPass::Overground).
    // A line that nothing hides is drawn whole at that point instead.
    const bool terrainOn = paintParameters.terrain && paintParameters.terrain->isEnabled();
    const auto& evaluatedLayer = static_cast<const LineLayerProperties&>(*evaluatedProperties).evaluated;
    const bool elevatedNow = terrainOn && impl_cast(baseImpl).isElevated();
    const bool unoccluded = evaluatedLayer.get<LineDepthOcclusionFactor>() == 0;
    const auto mode = !elevatedNow ? ElevationMode::Flat
                                   : (unoccluded ? ElevationMode::Unoccluded : ElevationMode::Split);
    struct LinePass {
        std::optional<LineElevationPass> elevation;
        bool occluded = false;
    };
    std::vector<LinePass> linePasses;
    switch (mode) {
        case ElevationMode::Flat:
            linePasses = {{}};
            break;
        case ElevationMode::Unoccluded:
            linePasses = {{LineElevationPass::Unoccluded}};
            break;
        case ElevationMode::Split:
            linePasses = {{LineElevationPass::Underground}, {LineElevationPass::Overground}};
            break;
    }
    // The parts 3D features hide are found in 3D, on the ground for a draped line, and drawn where something nearer
    // is already in the depth buffer. Off on the globe, whose own depth would count as nearer.
    const bool occludedNow = evaluatedLayer.get<LineOcclusionOpacity>() > 0 && mode != ElevationMode::Unoccluded &&
                             !state.isGlobeRendering();
    if (occludedNow) {
        linePasses.push_back({LineElevationPass::Overground, true});
    }
    const bool modeChanged = mode != elevationMode || occludedNow != drawsOccluded;
    elevationMode = mode;
    drawsOccluded = occludedNow;
    tileLayerGroup->setRenderToTerrain(!elevatedNow);
    tileLayerGroup->setDrawsOverground(elevatedNow);
    tileLayerGroup->setDrawsOccluded(occludedNow);

    const bool retainOffscreen = parameters && parameters->mode == MapMode::Continuous;
    stats.drawablesRemoved += pruneOrRetainDrawables(*tileLayerGroup, retainOffscreen, [&](gfx::Drawable& drawable) {
        const bool passChanged = passes == RenderPass::None || (drawable.getRenderPass() != passes &&
                                                                drawable.getRenderPass() != RenderPass::Overground &&
                                                                drawable.getRenderPass() != RenderPass::Occluded);
        return modeChanged || passChanged;
    });

    StringIDSetsPair propertiesAsUniforms;

    auto createLineBuilder = [&](const std::string& name,
                                 gfx::ShaderPtr shader) -> std::unique_ptr<gfx::DrawableBuilder> {
        std::unique_ptr<gfx::DrawableBuilder> builder = context.createDrawableBuilder(name);
        builder->setShader(std::static_pointer_cast<gfx::ShaderProgramBase>(shader));
        builder->setRenderPass(renderPass);
        builder->setSubLayerIndex(0);
        builder->setDepthType(gfx::DepthMaskType::ReadOnly);
        builder->setColorMode(renderPass == RenderPass::Translucent ? gfx::ColorMode::alphaBlended()
                                                                    : gfx::ColorMode::unblended());
        builder->setCullFaceMode(gfx::CullFaceMode::disabled());
        builder->setEnableStencil(true);

        return builder;
    };

    auto addAttributes =
        [&](gfx::DrawableBuilder& builder, const LineBucket& bucket, gfx::VertexAttributeArrayPtr&& vertexAttrs) {
            const auto vertexCount = bucket.vertices.elements();
            builder.setRawVertices({}, vertexCount, gfx::AttributeDataType::Short4);

            if (const auto& attr = vertexAttrs->set(idLinePosNormalVertexAttribute)) {
                attr->setSharedRawData(bucket.sharedVertices,
                                       offsetof(LineLayoutVertex, a1),
                                       /*vertexOffset=*/0,
                                       sizeof(LineLayoutVertex),
                                       gfx::AttributeDataType::Short2);
            }

            if (const auto& attr = vertexAttrs->set(idLineDataVertexAttribute)) {
                attr->setSharedRawData(bucket.sharedVertices,
                                       offsetof(LineLayoutVertex, a2),
                                       /*vertexOffset=*/0,
                                       sizeof(LineLayoutVertex),
                                       gfx::AttributeDataType::UByte4);
            }

            if (const auto& attr = vertexAttrs->set(idLineOffsetNormalVertexAttribute)) {
                attr->setSharedRawData(bucket.sharedVertices,
                                       offsetof(LineLayoutVertex, a3),
                                       /*vertexOffset=*/0,
                                       sizeof(LineLayoutVertex),
                                       gfx::AttributeDataType::Byte2);
            }

            builder.setVertexAttributes(std::move(vertexAttrs));
        };

    // An optional per-vertex attribute is bound when the bucket has it; otherwise the shader variant leaves it out,
    // as it does a paint attribute that is a uniform.
    const auto bindOptionalAttribute = [&](gfx::VertexAttributeArray& vertexAttrs,
                                           std::size_t id,
                                           std::string_view name,
                                           const auto& data,
                                           std::size_t offset,
                                           std::size_t stride,
                                           gfx::AttributeDataType type) {
        if (data) {
            if (const auto& attr = vertexAttrs.set(id)) {
                attr->setSharedRawData(data, offset, /*vertexOffset=*/0, stride, type);
            }
        } else {
            propertiesAsUniforms.first.emplace(name);
            propertiesAsUniforms.second.emplace(id);
        }
    };

    tileLayerGroup->setStencilTiles(renderTiles);

    // The ramp texture is shared by every tile of the layer.
    const auto ensureColorRampTexture = [&] {
        if (!colorRampTexture2D && colorRamp->valid()) {
            colorRampTexture2D = context.createTexture2D();
            colorRampTexture2D->setImage(colorRamp);
            colorRampTexture2D->setSamplerConfiguration({.filter = gfx::TextureFilterType::Linear,
                                                         .wrapU = gfx::TextureWrapType::Clamp,
                                                         .wrapV = gfx::TextureWrapType::Clamp});
        }
    };

    for (const RenderTile& tile : *renderTiles) {
        const auto& tileID = tile.getOverscaledTileID();

        const LayerRenderData* renderData = getRenderDataForPass(tile, renderPass);
        if (!renderData) {
            removeTile(renderPass, tileID);
            continue;
        }

        auto& bucket = static_cast<LineBucket&>(*renderData->bucket);
        // A bucket laid out before the layer took its profile has no heights to draw with
        if (!bucket.sharedTriangles->elements() || (elevatedNow && !bucket.isElevated())) {
            removeTile(renderPass, tileID);
            continue;
        }

        auto& paintPropertyBinders = bucket.paintPropertyBinders.at(getID());
        const auto& evaluated = getEvaluated<LineLayerProperties>(renderData->layerProperties);

        if (parameters->captureRenderedFeatures) {
            const auto& params = renderTree.getParameters().transformParams;
            captureRenderedFeatures(bucket, tile, paintPropertyBinders, evaluated, state, params);
        }

        const auto prevBucketID = getRenderTileBucketID(tileID);
        if (prevBucketID != util::SimpleIdentity::Empty && prevBucketID != bucket.getID()) {
            // This tile was previously set up from a different bucket, drop and re-create any drawables for it.
            removeTile(renderPass, tileID);
        }
        setRenderTileBucketID(tileID, bucket.getID());

        auto updateExisting = [&](gfx::Drawable& drawable) {
            // A drawable produced on a previous style/bucket should not be updated.
            if (drawable.getBucket().get() != &bucket) {
                return false;
            }
            // A paint change that keeps the program and binders hands the drawables to the new tweaker; rebuilding
            // them sends every tile back through the new-tile budget.
            if (drawable.getLayerTweaker() != layerTweaker) {
                const auto* previous = static_cast<const LineLayerTweaker*>(drawable.getLayerTweaker().get());
                if (!previous || previous->structure != structure) {
                    return false;
                }
                drawable.setLayerTweaker(layerTweaker);
            }
            drawable.setEnabled(true);
            drawable.setRenderTile(renderTilesOwner, &tile);
            return true;
        };
        if (updateTile(renderPass, tileID, std::move(updateExisting))) {
            continue;
        }

        // Progressive build budget: new tile (no drawables yet). Defer its construction when
        // the per-frame tile budget is spent; retried next frame (follow-up frame requested),
        // with the terrain drape keeping the parent/prior texture meanwhile.
        if (!context.allowNewTileBuild(std::hash<OverscaledTileID>{}(tileID))) {
            continue;
        }

        std::optional<LineElevationPass> elevationPass;
        bool occludedPass = false;
        const auto addDrawable = [&](std::unique_ptr<gfx::Drawable>&& drawable, LineLayerTweaker::LineType type) {
            drawable->setTileID(tileID);
            drawable->setType(mln::underlying_type(type));
            drawable->setLayerTweaker(layerTweaker);
            drawable->setRenderTile(renderTilesOwner, &tile);
            drawable->setBinders(renderData->bucket, &paintPropertyBinders);

            const bool roundCap = bucket.layout.get<LineCap>() == LineCapType::Round;
            const auto capType = roundCap ? LinePatternCap::Round : LinePatternCap::Square;
            auto data = std::make_unique<gfx::LineDrawableData>(capType);
            data->elevationPass = elevationPass;
            data->occluded = occludedPass;
            drawable->setData(std::move(data));

            if (elevationPass) {
                // The tile's clipping mask lies flat at sea level, so an elevated line clips itself to its tile. Only
                // the overground pass is tested against the depth of the terrain and the 3D layers; neither writes it.
                drawable->setIs3D(true);
                drawable->setEnableStencil(false);
                drawable->setEnableDepth(*elevationPass == LineElevationPass::Overground);
                drawable->setDepthMaskFor3D(gfx::DepthMaskType::ReadOnly);
                drawable->setRenderPass(*elevationPass == LineElevationPass::Underground ? RenderPass::Translucent
                                                                                         : RenderPass::Overground);
            }
            if (occludedPass) {
                // Only where something nearer is already in the depth buffer
                drawable->setRenderPass(RenderPass::Occluded);
                drawable->setDepthModeOverride(gfx::DepthMode{
                    .func = gfx::DepthFunctionType::Greater, .mask = gfx::DepthMaskType::ReadOnly, .range = {0, 1}});
            }

            tileLayerGroup->addDrawable(renderPass, tileID, std::move(drawable));
            ++stats.drawablesAdded;
        };

        for (const auto& pass : linePasses) {
            elevationPass = pass.elevation;
            occludedPass = pass.occluded;
            // A bucket laid out before the layer drew its hidden parts has no heights to find them with
            if (occludedPass && !bucket.sharedExtVertices) {
                continue;
            }
            propertiesAsUniforms.first.clear();
            propertiesAsUniforms.second.clear();

            auto vertexAttrs = context.createVertexAttributeArray();
            bindOptionalAttribute(*vertexAttrs,
                                  idLineElevationVertexAttribute,
                                  "a_elevation",
                                  elevationPass ? bucket.sharedExtVertices : nullptr,
                                  offsetof(LineExtLayoutVertex, a2),
                                  sizeof(LineExtLayoutVertex),
                                  gfx::AttributeDataType::Float4);
            vertexAttrs->readDataDrivenPaintProperties<LineColor,
                                                       LineBlur,
                                                       LineOpacity,
                                                       LineGapWidth,
                                                       LineOffset,
                                                       LineWidth,
                                                       LineFloorWidth,
                                                       LinePattern>(
                paintPropertyBinders, evaluated, propertiesAsUniforms, idLineColorVertexAttribute);

            const bool dashed = !evaluated.get<LineDasharray>().from.empty();
            if (dashed) {
                bindOptionalAttribute(*vertexAttrs,
                                      idLineOffsetDistanceVertexAttribute,
                                      "a_offset_distance",
                                      bucket.sharedOffsetDistances,
                                      0,
                                      sizeof(LineOffsetDistanceVertex),
                                      gfx::AttributeDataType::Float);
            }

            if (dashed && !unevaluated.get<LineGradient>().getValue().isUndefined()) {
                // dash array over a gradient
                if (!lineGradientSDFShaderGroup) {
                    lineGradientSDFShaderGroup = shaders.getShaderGroup("LineGradientSDFShader");
                    if (!lineGradientSDFShaderGroup) {
                        continue;
                    }
                }

                auto shader = lineGradientSDFShaderGroup->getOrCreateShader(
                    context, propertiesAsUniforms, projectionVariant, posNormalAttribName);
                if (!shader) {
                    continue;
                }

                auto builder = createLineBuilder("lineGradientSDF", std::move(shader));

                // vertices and attributes
                addAttributes(*builder, bucket, std::move(vertexAttrs));

                ensureColorRampTexture();
                if (colorRampTexture2D) {
                    builder->setTexture(colorRampTexture2D, idLineImageTexture);

                    setSegments(builder, bucket);

                    builder->flush(context);
                    for (auto& drawable : builder->clearDrawables()) {
                        addDrawable(std::move(drawable), LineLayerTweaker::LineType::GradientSDF);
                    }
                }
            } else if (dashed) {
                // dash array line (SDF)
                if (!lineSDFShaderGroup) {
                    lineSDFShaderGroup = shaders.getShaderGroup("LineSDFShader");
                    if (!lineSDFShaderGroup) {
                        continue;
                    }
                }

                auto shader = lineSDFShaderGroup->getOrCreateShader(
                    context, propertiesAsUniforms, projectionVariant, posNormalAttribName);
                if (!shader) {
                    continue;
                }

                auto builder = createLineBuilder("lineSDF", std::move(shader));

                // vertices, attributes and segments
                addAttributes(*builder, bucket, std::move(vertexAttrs));
                setSegments(builder, bucket);

                builder->flush(context);
                for (auto& drawable : builder->clearDrawables()) {
                    addDrawable(std::move(drawable), LineLayerTweaker::LineType::SDF);
                }
            } else if (!unevaluated.get<LinePattern>().isUndefined()) {
                // pattern line
                if (!linePatternShaderGroup) {
                    linePatternShaderGroup = shaders.getShaderGroup("LinePatternShader");
                    if (!linePatternShaderGroup) {
                        continue;
                    }
                }

                auto shader = linePatternShaderGroup->getOrCreateShader(
                    context, propertiesAsUniforms, projectionVariant, posNormalAttribName);
                if (!shader) {
                    continue;
                }

                auto builder = createLineBuilder("linePattern", std::move(shader));

                // vertices and attributes
                addAttributes(*builder, bucket, std::move(vertexAttrs));

                // texture
                if (const auto& atlases = tile.getAtlasTextures(); atlases && atlases->icon) {
                    auto iconTweaker = std::make_shared<gfx::DrawableAtlasesTweaker>(
                        atlases,
                        std::nullopt,
                        idLineImageTexture,
                        /*isText*/ false,
                        /*sdfIcons*/ true, // to force linear filter
                        /*rotationAlignment_*/ AlignmentType::Auto,
                        /*iconScaled*/ false,
                        /*textSizeIsZoomConstant_*/ false);

                    builder->addTweaker(std::move(iconTweaker));

                    setSegments(builder, bucket);

                    builder->flush(context);
                    for (auto& drawable : builder->clearDrawables()) {
                        addDrawable(std::move(drawable), LineLayerTweaker::LineType::Pattern);
                    }
                }
            } else if (!unevaluated.get<LineGradient>().getValue().isUndefined()) {
                // gradient line
                if (!lineGradientShaderGroup) {
                    lineGradientShaderGroup = shaders.getShaderGroup("LineGradientShader");
                    if (!lineGradientShaderGroup) {
                        continue;
                    }
                }

                auto shader = lineGradientShaderGroup->getOrCreateShader(
                    context, propertiesAsUniforms, projectionVariant, posNormalAttribName);
                if (!shader) {
                    continue;
                }

                auto builder = createLineBuilder("lineGradient", std::move(shader));

                // vertices and attributes
                addAttributes(*builder, bucket, std::move(vertexAttrs));

                ensureColorRampTexture();
                if (colorRampTexture2D) {
                    builder->setTexture(colorRampTexture2D, idLineImageTexture);

                    setSegments(builder, bucket);

                    builder->flush(context);
                    for (auto& drawable : builder->clearDrawables()) {
                        addDrawable(std::move(drawable), LineLayerTweaker::LineType::Gradient);
                    }
                }
            } else {
                // simple line, with the offset read per vertex when it follows `line-progress`
                const bool variableOffset = impl_cast(baseImpl).variableOffset() != nullptr;
                bindOptionalAttribute(*vertexAttrs,
                                      idLineVariableOffsetVertexAttribute,
                                      "a_line_offset",
                                      variableOffset ? bucket.sharedExtVertices : nullptr,
                                      offsetof(LineExtLayoutVertex, a1),
                                      sizeof(LineExtLayoutVertex),
                                      gfx::AttributeDataType::Float);

                if (!lineShaderGroup) {
                    lineShaderGroup = shaders.getShaderGroup("LineShader");
                    if (!lineShaderGroup) {
                        continue;
                    }
                }

                auto shader = lineShaderGroup->getOrCreateShader(
                    context, propertiesAsUniforms, projectionVariant, posNormalAttribName);
                if (!shader) {
                    continue;
                }

                auto builder = createLineBuilder("line", std::move(shader));

                // vertices, attributes and segments
                addAttributes(*builder, bucket, std::move(vertexAttrs));
                setSegments(builder, bucket);

                builder->flush(context);
                for (auto& drawable : builder->clearDrawables()) {
                    addDrawable(std::move(drawable), LineLayerTweaker::LineType::Simple);
                }
            }
        }
    }
}

} // namespace mln
