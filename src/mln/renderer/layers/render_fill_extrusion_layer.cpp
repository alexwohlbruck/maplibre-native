#include <mln/renderer/layers/render_fill_extrusion_layer.hpp>

#include <mln/geometry/feature_index.hpp>
#include <mln/gfx/cull_face_mode.hpp>
#include <mln/gfx/drawable_atlases_tweaker.hpp>
#include <mln/gfx/drawable_builder.hpp>
#include <mln/gfx/render_pass.hpp>
#include <mln/gfx/renderer_backend.hpp>
#include <mln/gfx/shader_registry.hpp>
#include <mln/map/tile_projector.hpp>
#include <mln/renderer/buckets/fill_extrusion_bucket.hpp>
#include <mln/renderer/image_manager.hpp>
#include <mln/renderer/layer_group.hpp>
#include <mln/renderer/layers/fill_extrusion_layer_tweaker.hpp>
#include <mln/renderer/paint_parameters.hpp>
#include <mln/renderer/render_static_data.hpp>
#include <mln/renderer/render_tile.hpp>
#include <mln/renderer/render_orchestrator.hpp>
#include <mln/renderer/render_terrain.hpp>
#include <mln/renderer/terrain_elevation_index.hpp>
#include <mln/renderer/render_tree.hpp>
#include <mln/renderer/tile_render_data.hpp>
#include <mln/renderer/update_parameters.hpp>
#include <mln/shaders/fill_extrusion_layer_ubo.hpp>
#include <mln/shaders/shader_program_base.hpp>
#include <mln/shaders/shading_ubo.hpp>
#include <mln/shading/shading_frame.hpp>
#include <mln/util/convert.hpp>
#include <mln/util/hash.hpp>
#include <mln/style/expression/image.hpp>
#include <mln/style/layers/fill_extrusion_layer_impl.hpp>
#include <mln/tile/geometry_tile.hpp>
#include <mln/tile/tile.hpp>
#include <mln/util/intersection_tests.hpp>
#include <mln/util/math.hpp>

namespace mln {

using namespace style;
using namespace shaders;

namespace {

inline const FillExtrusionLayer::Impl& impl_cast(const Immutable<style::Layer::Impl>& impl) {
    assert(impl->getTypeInfo() == FillExtrusionLayer::Impl::staticTypeInfo());
    return static_cast<const FillExtrusionLayer::Impl&>(*impl);
}

} // namespace

void RenderFillExtrusionLayer::captureRenderedFeatures(
    const FillExtrusionBucket& bucket,
    const RenderTile& tile,
    const FillExtrusionBinders& binders,
    const style::FillExtrusionPaintProperties::PossiblyEvaluated& evaluated,
    const TransformState& state,
    const TransformParameters& transformParams) {
    const auto& tileID = tile.getOverscaledTileID();

    // fill-extrusion-opacity does not support data-driven expressions
    const auto constantAlpha = evaluated.get<FillExtrusionOpacity>();
    if (constantAlpha == 0) {
        return;
    }

    const bool colorIsConstant = evaluated.template get<FillExtrusionColor>().isConstant();
    const auto& colorBinder = binders.template get<FillExtrusionColor>();
    if (colorIsConstant && std::get<0>(colorBinder->uniformValue(evaluated.get<FillExtrusionColor>())).a == 0) {
        return;
    }

    constexpr bool inViewportPixelUnits = false;
    constexpr bool nearClipped = true;
    constexpr bool aligned = false;
    const auto translation = evaluated.get<FillExtrusionTranslate>();
    const auto translationAnchor = evaluated.get<FillExtrusionTranslateAnchor>();
    const auto base = constOrDefault<FillExtrusionBase>(evaluated);
    const auto height = constOrDefault<FillExtrusionHeight>(evaluated);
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

        if (!colorIsConstant) {
            // Consider only the value for the first vertex of this feature, for now.
            const auto& [vertex] = colorBinder->getVertexValue(featureEntry.vertexOffset);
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

        // Each vertex is considered twice, once at the base z and once at the height z
        const auto vertexOffset = featureEntry.vertexOffset;
        const auto vertexCount = featureEntry.vertexCount;
        const auto getVertex = [&bucket, vertexOffset, vertexCount, base, height](std::size_t vi) {
            const auto& vertex = bucket.vertices.at(vertexOffset + (vi % vertexCount)).a1;
            const auto z = (vi < vertexCount) ? base : height;
            return vec3{vertex[0] + 0.0, vertex[1] + 0.0, z};
        };
        if (const auto bound = projector
                                   ? computeFeatureNDCBound(2 * vertexCount, *projector, tileTranslation, getVertex)
                                   : computeFeatureNDCBound(2 * vertexCount, *tileMatrix, getVertex)) {
            stats.addRenderedFeature(featureID, *bound, {tileID});
        }
    }
}

RenderFillExtrusionLayer::RenderFillExtrusionLayer(Immutable<style::FillExtrusionLayer::Impl> _impl)
    : RenderLayer(makeMutable<FillExtrusionLayerProperties>(std::move(_impl))),
      unevaluated(impl_cast(baseImpl).paint.untransitioned()) {
    styleDependencies = unevaluated.getDependencies();
}

RenderFillExtrusionLayer::~RenderFillExtrusionLayer() = default;

void RenderFillExtrusionLayer::transition(const TransitionParameters& parameters) {
    unevaluated = impl_cast(baseImpl).paint.transitioned(parameters, std::move(unevaluated));
    styleDependencies = unevaluated.getDependencies();
}

void RenderFillExtrusionLayer::evaluate(const PropertyEvaluationParameters& parameters) {
    const auto previousProperties = staticImmutableCast<FillExtrusionLayerProperties>(evaluatedProperties);
    auto properties = makeMutable<FillExtrusionLayerProperties>(
        staticImmutableCast<FillExtrusionLayer::Impl>(baseImpl),
        parameters.getCrossfadeParameters(),
        unevaluated.evaluate(parameters, previousProperties->evaluated));

    passes = (properties->evaluated.get<style::FillExtrusionOpacity>() > 0) ? RenderPass::Translucent
                                                                            : RenderPass::None;
    properties->renderPasses = mln::underlying_type(passes);
    evaluatedProperties = std::move(properties);

    if (layerTweaker) {
        layerTweaker->updateProperties(evaluatedProperties);
    }
    if (!isLayerRenderable() && baseImpl->visibility == style::VisibilityType::None) {
        removeAllDrawables();
    }
}

bool RenderFillExtrusionLayer::hasTransition() const {
    return unevaluated.hasTransition();
}

bool RenderFillExtrusionLayer::hasCrossfade() const {
    return getCrossfade<FillExtrusionLayerProperties>(evaluatedProperties).t != 1;
}

bool RenderFillExtrusionLayer::is3D() const {
    return true;
}

bool RenderFillExtrusionLayer::queryIntersectsFeature(const GeometryCoordinates& queryGeometry,
                                                      const GeometryTileFeature& feature,
                                                      const float,
                                                      const TransformState& transformState,
                                                      const float pixelsToTileUnits,
                                                      const TileProjector&,
                                                      const FeatureState&) const {
    const auto& evaluated = static_cast<const FillExtrusionLayerProperties&>(*evaluatedProperties).evaluated;
    auto translatedQueryGeometry = FeatureIndex::translateQueryGeometry(
        queryGeometry,
        evaluated.get<style::FillExtrusionTranslate>(),
        evaluated.get<style::FillExtrusionTranslateAnchor>(),
        static_cast<float>(transformState.getBearing()),
        pixelsToTileUnits);

    return util::polygonIntersectsMultiPolygon(translatedQueryGeometry.value_or(queryGeometry),
                                               feature.getGeometries());
}

void RenderFillExtrusionLayer::update(gfx::ShaderRegistry& shaders,
                                      gfx::Context& context,
                                      const TransformState& state,
                                      const std::shared_ptr<UpdateParameters>& updateParameters,
                                      const PaintParameters& paintParameters,
                                      const RenderTree& renderTree,
                                      UniqueChangeRequestVec& changes) {
    updateProjectionVariant(state);
    stats.renderedFeatures.clear();

    if (!renderTiles || renderTiles->empty() || passes == RenderPass::None) {
        removeAllDrawables();
        return;
    }
    const bool onTerrain = paintParameters.terrain && paintParameters.terrain->isEnabled();
    if (onTerrain != grounded) {
        removeAllDrawables();
        grounded = onTerrain;
    }
    updateCasts(shaders, context, updateParameters);

    // Set up a layer group
    if (!layerGroup) {
        if (auto layerGroup_ = context.createTileLayerGroup(layerIndex, /*initialCapacity=*/64, getID(), false)) {
            setLayerGroup(std::move(layerGroup_), changes);
        } else {
            return;
        }
    }

    if (!layerTweaker) {
        layerTweaker = std::make_shared<FillExtrusionLayerTweaker>(getID(), evaluatedProperties);
        layerGroup->addLayerTweaker(layerTweaker);
    }

    if (!fillExtrusionGroup) {
        fillExtrusionGroup = shaders.getShaderGroup("FillExtrusionShader");
    }
    if (!fillExtrusionPatternGroup) {
        fillExtrusionPatternGroup = shaders.getShaderGroup("FillExtrusionPatternShader");
    }

    auto* tileLayerGroup = static_cast<TileLayerGroup*>(layerGroup.get());

    const auto& evaluated = static_cast<const FillExtrusionLayerProperties&>(*evaluatedProperties).evaluated;

    constexpr auto drawPass = RenderPass::Translucent;

    const bool retainOffscreen = updateParameters && updateParameters->mode == MapMode::Continuous;
    stats.drawablesRemoved += pruneOrRetainDrawables(
        *tileLayerGroup, retainOffscreen, [&](gfx::Drawable& drawable) { return !(drawable.getRenderPass() & drawPass); });

    const auto layerPrefix = getID() + "/";
    const auto hasPattern = !unevaluated.get<FillExtrusionPattern>().isUndefined();
    const auto opaque = evaluated.get<FillExtrusionOpacity>() >= 1 && !hasPattern;
    if (opaque != lastOpaque) {
        removeAllDrawables();
        lastOpaque = opaque;
    }

    std::unique_ptr<gfx::DrawableBuilder> depthBuilder;
    std::unique_ptr<gfx::DrawableBuilder> colorBuilder;

    const auto& shaderGroup = hasPattern ? fillExtrusionPatternGroup : fillExtrusionGroup;
    if (!shaderGroup) {
        removeAllDrawables();
        return;
    }

    tileLayerGroup->setStencilTiles(renderTiles);

#if MLN_USE_FILL_EXTRUSION_INSTANCING
    if (!fillExtrusionInstancedGroup) {
        fillExtrusionInstancedGroup = shaders.getShaderGroup("FillExtrusionInstancedShader");
    }
    if (!fillExtrusionPatternInstancedGroup) {
        fillExtrusionPatternInstancedGroup = shaders.getShaderGroup("FillExtrusionPatternInstancedShader");
    }

    if (!staticDataVertices) {
        staticDataVertices = std::make_shared<FillExtrusionVertexVector>(RenderStaticData::fillExtrusionVertices());
    }
    if (!staticDataIndices) {
        staticDataIndices = std::make_shared<TriangleIndexVector>(RenderStaticData::fillExtrusionTriangleIndices());
    }

    const auto& instancedShaderGroup = hasPattern ? fillExtrusionPatternInstancedGroup : fillExtrusionInstancedGroup;
    if (!instancedShaderGroup) {
        removeAllDrawables();
        return;
    }

    const auto instanceVertexCount = staticDataVertices->elements();
    std::unique_ptr<gfx::DrawableBuilder> instancedDepthBuilder;
    std::unique_ptr<gfx::DrawableBuilder> instancedColorBuilder;
    StringIDSetsPair instancePropertiesAsUniforms;
#endif

    StringIDSetsPair propertiesAsUniforms;
    for (const RenderTile& tile : *renderTiles) {
        const auto& tileID = tile.getOverscaledTileID();

        const auto* optRenderData = getRenderDataForPass(tile, drawPass);
        if (!optRenderData || !optRenderData->bucket || !optRenderData->bucket->hasData()) {
            removeTile(drawPass, tileID);
            continue;
        }

        const auto& renderData = *optRenderData;
        auto& bucket = static_cast<FillExtrusionBucket&>(*renderData.bucket);

        const auto prevBucketID = getRenderTileBucketID(tileID);
        if (prevBucketID != util::SimpleIdentity::Empty && prevBucketID != bucket.getID()) {
            // This tile was previously set up from a different bucket, drop and re-create any drawables for it.
            removeTile(drawPass, tileID);
        }
        setRenderTileBucketID(tileID, bucket.getID());

        gfx::DrawableTweakerPtr tweaker;
        if (depthBuilder) {
            depthBuilder->clearTweakers();
        }
        if (colorBuilder) {
            colorBuilder->clearTweakers();
        }

        const auto vertexCount = bucket.vertices.elements();
        auto& binders = bucket.paintPropertyBinders.at(getID());

        // Capture rendered features if requested
        if (updateParameters && updateParameters->captureRenderedFeatures) {
            const auto& params = renderTree.getParameters().transformParams;
            captureRenderedFeatures(bucket, tile, binders, evaluated, state, params);
        }

        // If we already have drawables for this tile, update them.
        auto updateExisting = [&](gfx::Drawable& drawable) {
            // A drawable produced on a previous style/bucket should not be updated.
            if (drawable.getLayerTweaker() != layerTweaker || drawable.getBucket().get() != &bucket) {
                return false;
            }
            drawable.setEnabled(true);
            drawable.setRenderTile(renderTilesOwner, &tile);
            return true;
        };
        if (updateTile(drawPass, tileID, std::move(updateExisting))) {
            continue;
        }

        propertiesAsUniforms.first.clear();
        propertiesAsUniforms.second.clear();

        auto vertexAttrs = context.createVertexAttributeArray();
        vertexAttrs->readDataDrivenPaintProperties<FillExtrusionBase,
                                                   FillExtrusionColor,
                                                   FillExtrusionHeight,
                                                   FillExtrusionPattern,
                                                   FillExtrusionRoofColor,
                                                   FillExtrusionFacadeStyle,
                                                   FillExtrusionFacadeSeed>(
            binders, evaluated, propertiesAsUniforms, idFillExtrusionBaseVertexAttribute);

        const auto shader = std::static_pointer_cast<gfx::ShaderProgramBase>(
            shaderGroup->getOrCreateShader(context, propertiesAsUniforms, projectionVariant));
        if (!shader) {
            continue;
        }

#if MLN_USE_FILL_EXTRUSION_INSTANCING
        if (instancedDepthBuilder) {
            instancedDepthBuilder->clearTweakers();
        }
        if (instancedColorBuilder) {
            instancedColorBuilder->clearTweakers();
        }

        instancePropertiesAsUniforms.first.clear();
        instancePropertiesAsUniforms.second.clear();

        auto instanceAttrs = context.createVertexAttributeArray();
        instanceAttrs->readDataDrivenPaintProperties<FillExtrusionBase,
                                                     FillExtrusionColor,
                                                     FillExtrusionHeight,
                                                     FillExtrusionPattern,
                                                     FillExtrusionRoofColor,
                                                     FillExtrusionFacadeStyle,
                                                     FillExtrusionFacadeSeed>(
            binders, evaluated, instancePropertiesAsUniforms, idFillExtrusionBaseVertexAttribute);

        const auto instancedShader = std::static_pointer_cast<gfx::ShaderProgramBase>(
            instancedShaderGroup->getOrCreateShader(context, instancePropertiesAsUniforms, projectionVariant));
        if (!instancedShader) {
            continue;
        }
#endif

        // The non-pattern path in `render()` only uses two-pass rendering if there's translucency.
        // The pattern path always uses two passes.
        const auto doDepthPass = (!opaque || hasPattern);

        if (doDepthPass && !depthBuilder) {
            if (auto builder = context.createDrawableBuilder(layerPrefix + "depth")) {
                builder->setShader(shader);
                builder->setIs3D(true);
                builder->setEnableColor(false);
                builder->setRenderPass(drawPass);
                builder->setCullFaceMode(gfx::CullFaceMode::backCCW());
                builder->setDrawPriority(0);
                if (tweaker) {
                    builder->addTweaker(tweaker);
                }
                depthBuilder = std::move(builder);
            }
        }
        if (!colorBuilder) {
            if (auto builder = context.createDrawableBuilder(layerPrefix + "color")) {
                builder->setShader(shader);
                builder->setIs3D(true);
                builder->setEnableColor(true);
                builder->setColorMode(opaque ? gfx::ColorMode::unblended() : gfx::ColorMode::alphaBlended());
                builder->setRenderPass(drawPass);
                builder->setCullFaceMode(gfx::CullFaceMode::backCCW());
                builder->setDrawPriority(1);
                if (tweaker) {
                    builder->addTweaker(tweaker);
                }
                colorBuilder = std::move(builder);
            }
        }

        if (hasPattern && !tweaker) {
            if (const auto& atlases = tile.getAtlasTextures()) {
                tweaker = std::make_shared<gfx::DrawableAtlasesTweaker>(atlases,
                                                                        std::nullopt,
                                                                        idFillExtrusionImageTexture,
                                                                        /*isText=*/false,
                                                                        false,
                                                                        style::AlignmentType::Auto,
                                                                        false,
                                                                        false);
                if (depthBuilder) {
                    depthBuilder->addTweaker(tweaker);
                }
                if (colorBuilder) {
                    colorBuilder->addTweaker(tweaker);
                }

#if MLN_USE_FILL_EXTRUSION_INSTANCING
                if (instancedDepthBuilder) {
                    instancedDepthBuilder->addTweaker(tweaker);
                }
                if (instancedColorBuilder) {
                    instancedColorBuilder->addTweaker(tweaker);
                }
#endif
            }
        }

        if (const auto& attr = vertexAttrs->set(idFillExtrusionPosVertexAttribute)) {
            attr->setSharedRawData(bucket.sharedVertices,
                                   offsetof(FillExtrusionLayoutVertex, a1),
                                   /*vertexOffset=*/0,
                                   sizeof(FillExtrusionLayoutVertex),
                                   gfx::AttributeDataType::Short2);
        }

        if (const auto& attr = vertexAttrs->set(idFillExtrusionDecimalsEdAttribute)) {
            attr->setSharedRawData(bucket.sharedVertices,
                                   offsetof(FillExtrusionLayoutVertex, a2),
                                   /*vertexOffset=*/0,
                                   sizeof(FillExtrusionLayoutVertex),
                                   gfx::AttributeDataType::UShort2);
        }

#if !MLN_USE_FILL_EXTRUSION_INSTANCING
        if (const auto& attr = vertexAttrs->set(idFillExtrusionNormal2DVertexAttribute)) {
            attr->setSharedRawData(bucket.sharedVertices,
                                   offsetof(FillExtrusionLayoutVertex, a3),
                                   /*vertexOffset=*/0,
                                   sizeof(FillExtrusionLayoutVertex),
                                   gfx::AttributeDataType::Short2);
        }
#endif
#if MLN_USE_FILL_EXTRUSION_INSTANCING
        constexpr std::size_t centroidOffset = offsetof(FillExtrusionLayoutVertex, a3);
#else
        constexpr std::size_t centroidOffset = offsetof(FillExtrusionLayoutVertex, a4);
#endif
        if (const auto& attr = vertexAttrs->set(idFillExtrusionCentroidVertexAttribute)) {
            attr->setSharedRawData(bucket.sharedVertices,
                                   centroidOffset,
                                   /*vertexOffset=*/0,
                                   sizeof(FillExtrusionLayoutVertex),
                                   gfx::AttributeDataType::Short2);
        }
        const auto setGround = [&](gfx::VertexAttributeArray& attrs) {
            if (!grounded) return;
            if (const auto& attr = attrs.set(idFillExtrusionAnchorElevationVertexAttribute)) {
                attr->setSharedRawData(bucket.ensureGround(),
                                       0,
                                       /*vertexOffset=*/0,
                                       sizeof(FillExtrusionGroundVertex),
                                       gfx::AttributeDataType::Float2);
            }
        };
        setGround(*vertexAttrs);

        if (doDepthPass) {
            depthBuilder->setRawVertices({}, vertexCount, gfx::AttributeDataType::Short2);
            depthBuilder->setVertexAttributes(vertexAttrs);
        }

        colorBuilder->setEnableStencil(doDepthPass);
        colorBuilder->setRawVertices({}, vertexCount, gfx::AttributeDataType::Short2);
        colorBuilder->setVertexAttributes(std::move(vertexAttrs));

        const auto finish = [&](gfx::DrawableBuilder& builder) {
            if (!bucket.sharedTriangles->elements()) {
                return;
            }
            builder.setSegments(gfx::Triangles(),
                                bucket.sharedTriangles,
                                bucket.triangleSegments.data(),
                                bucket.triangleSegments.size());

            builder.flush(context);

            for (auto& drawable : builder.clearDrawables()) {
                drawable->setTileID(tileID);
                drawable->setType(static_cast<std::size_t>(hasPattern));
                drawable->setLayerTweaker(layerTweaker);
                drawable->setBinders(renderData.bucket, &binders);
                drawable->setRenderTile(renderTilesOwner, &tile);

                tileLayerGroup->addDrawable(drawPass, tileID, std::move(drawable));
                ++stats.drawablesAdded;
            }
        };
        if (doDepthPass) {
            finish(*depthBuilder);
        }
        finish(*colorBuilder);

#if MLN_USE_FILL_EXTRUSION_INSTANCING
        if (doDepthPass && !instancedDepthBuilder) {
            if (auto builder = context.createDrawableBuilder(layerPrefix + "depthInstanced")) {
                builder->setShader(instancedShader);
                builder->setIs3D(true);
                builder->setEnableColor(false);
                builder->setRenderPass(drawPass);
                builder->setCullFaceMode(gfx::CullFaceMode::backCCW());
                builder->setDrawPriority(0);
                if (tweaker) {
                    builder->addTweaker(tweaker);
                }
                instancedDepthBuilder = std::move(builder);
            }
        }
        if (!instancedColorBuilder) {
            if (auto builder = context.createDrawableBuilder(layerPrefix + "colorInstanced")) {
                builder->setShader(instancedShader);
                builder->setIs3D(true);
                builder->setEnableColor(true);
                builder->setColorMode(opaque ? gfx::ColorMode::unblended() : gfx::ColorMode::alphaBlended());
                builder->setRenderPass(drawPass);
                builder->setCullFaceMode(gfx::CullFaceMode::backCCW());
                builder->setDrawPriority(1);
                if (tweaker) {
                    builder->addTweaker(tweaker);
                }
                instancedColorBuilder = std::move(builder);
            }
        }

        auto instanceVertexAttrs = context.createVertexAttributeArray();
        if (const auto& attr = instanceVertexAttrs->set(idFillExtrusionPosVertexAttribute)) {
            attr->setSharedRawData(staticDataVertices,
                                   offsetof(FillExtrusionStaticVertex, a1),
                                   /*vertexOffset=*/0,
                                   sizeof(FillExtrusionStaticVertex),
                                   gfx::AttributeDataType::Short2);
        }
        if (const auto& attr = instanceAttrs->set(idFillExtrusionOutlinePosAttribute)) {
            attr->setSharedRawData(bucket.sharedVertices,
                                   offsetof(FillExtrusionLayoutVertex, a1),
                                   /*vertexOffset=*/0,
                                   sizeof(FillExtrusionLayoutVertex),
                                   gfx::AttributeDataType::Short2);
        }
        if (const auto& attr = instanceAttrs->set(idFillExtrusionDecimalsEdAttribute)) {
            attr->setSharedRawData(bucket.sharedVertices,
                                   offsetof(FillExtrusionLayoutVertex, a2),
                                   /*vertexOffset=*/0,
                                   sizeof(FillExtrusionLayoutVertex),
                                   gfx::AttributeDataType::UShort2);
        }
        setGround(*instanceAttrs);
        if (doDepthPass) {
            instancedDepthBuilder->setRawVertices({}, instanceVertexCount, gfx::AttributeDataType::Short2);
            instancedDepthBuilder->setVertexAttributes(instanceVertexAttrs);
            instancedDepthBuilder->setInstanceAttributes(instanceAttrs);
        }

        instancedColorBuilder->setEnableStencil(doDepthPass);
        instancedColorBuilder->setRawVertices({}, instanceVertexCount, gfx::AttributeDataType::Short2);
        instancedColorBuilder->setVertexAttributes(std::move(instanceVertexAttrs));
        instancedColorBuilder->setInstanceAttributes(std::move(instanceAttrs));

        const auto finishInstance = [&](gfx::DrawableBuilder& instancedBuilder) {
            if (!staticDataIndices->elements()) {
                return;
            }
            instancedBuilder.setSegments(
                gfx::Triangles(), staticDataIndices, bucket.instanceSegments.data(), bucket.instanceSegments.size());

            instancedBuilder.flush(context);

            for (auto& drawable : instancedBuilder.clearDrawables()) {
                drawable->setTileID(tileID);
                drawable->setType(static_cast<std::size_t>(hasPattern));
                drawable->setLayerTweaker(layerTweaker);
                drawable->setBinders(renderData.bucket, &binders);
                drawable->setRenderTile(renderTilesOwner, &tile);

                tileLayerGroup->addDrawable(drawPass, tileID, std::move(drawable));
                ++stats.drawablesAdded;
            }
        };
        if (doDepthPass) {
            finishInstance(*instancedDepthBuilder);
        }
        finishInstance(*instancedColorBuilder);
#endif
    }
}

bool RenderFillExtrusionLayer::castsShadows() const {
    const auto& evaluated = static_cast<const FillExtrusionLayerProperties&>(*evaluatedProperties).evaluated;
    return passes != RenderPass::None && evaluated.get<FillExtrusionCastShadows>();
}

std::size_t RenderFillExtrusionLayer::removeAllDrawables() {
    clearCasts();
    return RenderLayer::removeAllDrawables();
}

void RenderFillExtrusionLayer::markLayerRenderable(bool willRender, UniqueChangeRequestVec& changes) {
    RenderLayer::markLayerRenderable(willRender, changes);
    if (!willRender && baseImpl->visibility == style::VisibilityType::None) {
        removeAllDrawables();
    }
}

void RenderFillExtrusionLayer::clearCasts() {
    for (auto& group : castGroups) {
        if (group) {
            stats.drawablesRemoved += group->getDrawableCount();
            group->clearDrawables();
        }
    }
    castBuckets.clear();
    castRetainedOrder.clear();
    castRetainedSet.clear();
}

bool RenderFillExtrusionLayer::hasCasts() const {
    return castGroups[0] && !castGroups[0]->empty();
}

void RenderFillExtrusionLayer::updateCasts(gfx::ShaderRegistry& shaders,
                                           gfx::Context& context,
                                           const std::shared_ptr<UpdateParameters>& updateParameters) {
    const bool casts = updateParameters && updateParameters->shading && castsShadows() &&
                       unevaluated.get<FillExtrusionPattern>().isUndefined();
    if (!casts) {
        clearCasts();
        return;
    }
    for (auto& group : castGroups) {
        if (!group) {
            group = context.createLayerGroup(layerIndex, /*initialCapacity=*/16, getID() + "/cast", false);
            if (!group) return;
        }
    }
    if (!castShaderGroup) castShaderGroup = shaders.getShaderGroup("ShadingCastShader");
#if MLN_USE_FILL_EXTRUSION_INSTANCING
    if (!castInstancedShaderGroup) castInstancedShaderGroup = shaders.getShaderGroup("ShadingCastInstancedShader");
    if (!castInstancedShaderGroup) return;
    if (!staticDataVertices) {
        staticDataVertices = std::make_shared<FillExtrusionVertexVector>(RenderStaticData::fillExtrusionVertices());
    }
    if (!staticDataIndices) {
        staticDataIndices = std::make_shared<TriangleIndexVector>(RenderStaticData::fillExtrusionTriangleIndices());
    }
#endif
    if (!castShaderGroup) return;

    constexpr auto drawPass = RenderPass::Translucent;
    const auto& evaluated = static_cast<const FillExtrusionLayerProperties&>(*evaluatedProperties).evaluated;

    // Tiles that left the cover are disabled and LRU-retained in Continuous mode so returning to
    // the same bucket reuses its uploaded shadow cast VAOs; tiles whose bucket changed are rebuilt.
    std::map<OverscaledTileID, util::SimpleIdentity> current;
    for (const RenderTile& tile : *renderTiles) {
        const auto* data = getRenderDataForPass(tile, drawPass);
        if (data && data->bucket && data->bucket->hasData()) {
            current.emplace(tile.getOverscaledTileID(), data->bucket->getID());
        }
    }
    const bool retainOffscreen = updateParameters && updateParameters->mode == MapMode::Continuous;
    if (!retainOffscreen) {
        castRetainedOrder.clear();
        castRetainedSet.clear();
        const auto stale = [&](gfx::Drawable& drawable) {
            const auto& tileID = drawable.getTileID();
            if (!tileID) return true;
            const auto now = current.find(*tileID);
            const auto built = castBuckets.find(*tileID);
            return now == current.end() || built == castBuckets.end() || now->second != built->second;
        };
        for (auto& group : castGroups) {
            stats.drawablesRemoved += static_cast<LayerGroup&>(*group).removeDrawablesIf(stale);
        }
        std::erase_if(castBuckets, [&](const auto& entry) {
            const auto now = current.find(entry.first);
            return now == current.end() || now->second != entry.second;
        });
    } else {
        unordered_set<OverscaledTileID> evict;
        for (auto it = castBuckets.begin(); it != castBuckets.end();) {
            const auto now = current.find(it->first);
            if (now != current.end()) {
                if (now->second != it->second) {
                    evict.insert(it->first);
                    castRetainedSet.erase(it->first);
                    it = castBuckets.erase(it);
                    continue;
                }
                castRetainedSet.erase(it->first);
            } else if (castRetainedSet.insert(it->first).second) {
                castRetainedOrder.push_back(it->first);
            }
            ++it;
        }
        if (!castRetainedOrder.empty()) {
            std::erase_if(castRetainedOrder, [&](const OverscaledTileID& id) { return !castRetainedSet.contains(id); });
            while (castRetainedOrder.size() > maxRetainedOffscreenTiles) {
                const auto oldest = castRetainedOrder.front();
                castRetainedOrder.pop_front();
                castRetainedSet.erase(oldest);
                castBuckets.erase(oldest);
                evict.insert(oldest);
            }
        }
        if (!evict.empty()) {
            for (auto& group : castGroups) {
                stats.drawablesRemoved += static_cast<LayerGroup&>(*group).removeDrawablesIf([&](gfx::Drawable& d) {
                    const auto& tileID = d.getTileID();
                    return !tileID || evict.contains(*tileID);
                });
            }
        }
        std::unordered_map<OverscaledTileID, const RenderTile*> tilePtrs;
        tilePtrs.reserve(renderTiles->size());
        for (const RenderTile& tile : *renderTiles) {
            tilePtrs.emplace(tile.getOverscaledTileID(), &tile);
        }
        for (auto& group : castGroups) {
            static_cast<LayerGroup&>(*group).visitDrawables([&](gfx::Drawable& drawable) {
                const auto& tileID = drawable.getTileID();
                if (!tileID) return;
                const bool active = current.contains(*tileID);
                drawable.setEnabled(active);
                if (active) {
                    if (const auto it = tilePtrs.find(*tileID); it != tilePtrs.end()) {
                        drawable.setRenderTile(renderTilesOwner, it->second);
                    }
                } else {
                    drawable.clearRenderTile();
                }
            });
        }
    }

    for (const RenderTile& tile : *renderTiles) {
        const auto& tileID = tile.getOverscaledTileID();
        if (!current.contains(tileID) || castBuckets.contains(tileID)) continue;
        const auto& renderData = *getRenderDataForPass(tile, drawPass);
        auto& bucket = static_cast<FillExtrusionBucket&>(*renderData.bucket);
        auto& binders = bucket.paintPropertyBinders.at(getID());
        if (!bucket.sharedTriangles->elements()) continue;

        StringIDSetsPair propertiesAsUniforms;
        auto attributes = context.createVertexAttributeArray();
        attributes->readDataDrivenPaintProperties<FillExtrusionBase,
                                                  FillExtrusionHeight,
                                                  FillExtrusionFacadeStyle,
                                                  FillExtrusionFacadeSeed>(
            binders, evaluated, propertiesAsUniforms, idShadingCastBaseVertexAttribute);
        const auto shader = std::static_pointer_cast<gfx::ShaderProgramBase>(
            castShaderGroup->getOrCreateShader(context, propertiesAsUniforms, gfx::ProjectionVariant::Mercator));
        if (!shader) continue;

        const auto share = [&](gfx::VertexAttributeArray& array, std::size_t id, std::size_t offset, auto type) {
            if (const auto& attr = array.set(id)) {
                attr->setSharedRawData(
                    bucket.sharedVertices, offset, /*vertexOffset=*/0, sizeof(FillExtrusionLayoutVertex), type);
            }
        };
        share(*attributes, idShadingCastPosVertexAttribute, offsetof(FillExtrusionLayoutVertex, a1), gfx::AttributeDataType::Short2);
        share(*attributes, idShadingCastDecimalsEdAttribute, offsetof(FillExtrusionLayoutVertex, a2), gfx::AttributeDataType::UShort2);
#if MLN_USE_FILL_EXTRUSION_INSTANCING
        share(*attributes, idShadingCastCentroidVertexAttribute, offsetof(FillExtrusionLayoutVertex, a3), gfx::AttributeDataType::Short2);
#else
        share(*attributes, idShadingCastCentroidVertexAttribute, offsetof(FillExtrusionLayoutVertex, a4), gfx::AttributeDataType::Short2);
#endif
        const auto shareGround = [&](gfx::VertexAttributeArray& array) {
            if (!grounded) return;
            if (const auto& attr = array.set(idShadingCastAnchorElevationVertexAttribute)) {
                attr->setSharedRawData(bucket.ensureGround(),
                                       0,
                                       /*vertexOffset=*/0,
                                       sizeof(FillExtrusionGroundVertex),
                                       gfx::AttributeDataType::Float2);
            }
        };
        shareGround(*attributes);

        const auto add = [&](CastPass pass,
                             const gfx::ShaderProgramBasePtr& program,
                             const gfx::VertexAttributeArrayPtr& vertices,
                             const gfx::VertexAttributeArrayPtr& instances,
                             std::size_t vertexCount,
                             const std::shared_ptr<gfx::IndexVector<gfx::Triangles>>& indices,
                             const SegmentVector& segments,
                             const std::string& name) {
            auto builder = context.createDrawableBuilder(getID() + "/" + name);
            builder->setShader(program);
            builder->setIs3D(true);
            builder->setRenderPass(drawPass);
            builder->setEnableStencil(false);
            builder->setCullFaceMode(gfx::CullFaceMode::disabled());
            if (pass == CastPass::Sun) {
                builder->setEnableColor(false);
                builder->setEnableDepth(true);
                builder->setDepthType(gfx::DepthMaskType::ReadWrite);
            } else {
                builder->setEnableColor(true);
                builder->setEnableDepth(false);
                builder->setColorMode(gfx::ColorMode::unblended());
            }
            builder->setRawVertices({}, vertexCount, gfx::AttributeDataType::Short2);
            builder->setVertexAttributes(vertices);
            if (instances) builder->setInstanceAttributes(instances);
            builder->setSegments(gfx::Triangles(), indices, segments.data(), segments.size());
            builder->flush(context);
            for (auto& drawable : builder->clearDrawables()) {
                drawable->setTileID(tileID);
                drawable->setBinders(renderData.bucket, &binders);
                drawable->setRenderTile(renderTilesOwner, &tile);
                drawable->setType(static_cast<std::size_t>(pass));
                if (pass == CastPass::Sun) {
                    // Each surface pushed back from the sun, so it does not shadow itself
                    drawable->setDepthBias(gfx::Drawable::DepthBias{.slope = 1.5f, .constant = 2.0f});
                    drawable->setDepthModeOverride(gfx::DepthMode{
                        .func = gfx::DepthFunctionType::Less, .mask = gfx::DepthMaskType::ReadWrite, .range = {0, 1}});
                }
                static_cast<LayerGroup&>(*castGroups[static_cast<std::size_t>(pass)]).addDrawable(std::move(drawable));
                ++stats.drawablesAdded;
            }
        };

        const auto vertexCount = bucket.vertices.elements();
        // The roofs (and, without instancing, the walls) from the bucket's triangles
        for (const auto pass : {CastPass::Sun, CastPass::Occlusion, CastPass::Lit}) {
            add(pass, shader, attributes, nullptr, vertexCount, bucket.sharedTriangles, bucket.triangleSegments, "cast");
        }
#if MLN_USE_FILL_EXTRUSION_INSTANCING
        // The walls, one instance per outline edge, cast from the sun; from overhead they are lines
        StringIDSetsPair instanceProperties;
        auto instances = context.createVertexAttributeArray();
        instances->readDataDrivenPaintProperties<FillExtrusionBase,
                                                 FillExtrusionHeight,
                                                 FillExtrusionFacadeStyle,
                                                 FillExtrusionFacadeSeed>(
            binders, evaluated, instanceProperties, idShadingCastBaseVertexAttribute);
        share(*instances, idShadingCastOutlinePosAttribute, offsetof(FillExtrusionLayoutVertex, a1), gfx::AttributeDataType::Short2);
        share(*instances, idShadingCastDecimalsEdAttribute, offsetof(FillExtrusionLayoutVertex, a2), gfx::AttributeDataType::UShort2);
        shareGround(*instances);
        const auto wallShader = std::static_pointer_cast<gfx::ShaderProgramBase>(
            castInstancedShaderGroup->getOrCreateShader(context, instanceProperties, gfx::ProjectionVariant::Mercator));
        if (wallShader && staticDataIndices->elements()) {
            auto quad = context.createVertexAttributeArray();
            if (const auto& attr = quad->set(idShadingCastPosVertexAttribute)) {
                attr->setSharedRawData(staticDataVertices,
                                       offsetof(FillExtrusionStaticVertex, a1),
                                       /*vertexOffset=*/0,
                                       sizeof(FillExtrusionStaticVertex),
                                       gfx::AttributeDataType::Short2);
            }
            add(CastPass::Sun, wallShader, quad, instances, staticDataVertices->elements(), staticDataIndices,
                bucket.instanceSegments, "cast-walls");
        }
#endif
        castBuckets.emplace(tileID, bucket.getID());
    }
}

void RenderFillExtrusionLayer::castKey(std::vector<double>& key, double zoom, const PaintParameters&) const {
    if (!renderTiles) return;
    const auto& evaluated = static_cast<const FillExtrusionLayerProperties&>(*evaluatedProperties).evaluated;
    // A height that still depends on the zoom is drawn again as the zoom moves through its tile's level
    const auto grows = [&](const auto& value, double tileZoom) {
        return value.match([](const auto&) { return false; },
                           [&](const style::PropertyExpression<float>& expression) {
                               if (expression.isZoomConstant()) return false;
                               const auto stops = expression.getCoveringStops(static_cast<float>(tileZoom),
                                                                               static_cast<float>(tileZoom + 1));
                               return shading::changesOverTileZoom(tileZoom, {stops.min, stops.max});
                           });
    };
    for (const RenderTile& tile : *renderTiles) {
        const auto& id = tile.getOverscaledTileID();
        const auto built = castBuckets.find(id);
        if (built == castBuckets.end()) continue;
        const auto* data = getRenderDataForPass(tile, RenderPass::Translucent);
        if (!data || !data->bucket) continue;
        const auto& bucket = static_cast<const FillExtrusionBucket&>(*data->bucket);
        const double tileZoom = id.overscaledZ;
        const bool zoomed = grows(evaluated.get<FillExtrusionHeight>(), tileZoom) ||
                            grows(evaluated.get<FillExtrusionBase>(), tileZoom);
        key.insert(key.end(),
                   {static_cast<double>(built->second.id()),
                    static_cast<double>(id.canonical.z),
                    static_cast<double>(id.canonical.x),
                    static_cast<double>(id.canonical.y),
                    static_cast<double>(id.wrap),
                    static_cast<double>(bucket.paintRevision),
                    zoomed ? std::floor(std::clamp(zoom - tileZoom, 0.0, 1.0) * 10.0) / 10.0 : 0.0});
        if (grounded) key.push_back(static_cast<double>(bucket.groundRevision));
    }
}

void RenderFillExtrusionLayer::drawCast(CastPass pass,
                                        RenderOrchestrator& orchestrator,
                                        PaintParameters& parameters,
                                        const TileMatrix& tileMatrix,
                                        const gfx::UniformBufferPtr& shading) {
    auto& group = castGroups[static_cast<std::size_t>(pass)];
    if (!group || group->empty()) return;
    auto& context = parameters.context;
    const auto& evaluated = static_cast<const FillExtrusionLayerProperties&>(*evaluatedProperties).evaluated;
    const auto zoom = static_cast<float>(parameters.state.getZoom());
    group->mutableUniformBuffers().set(idShadingCastShadingUBO, shading);
    static_cast<LayerGroup&>(*group).visitDrawables([&](gfx::Drawable& drawable) {
        if (!drawable.getEnabled()) return;
        const auto& tileID = drawable.getTileID();
        auto* binders = static_cast<FillExtrusionBinders*>(drawable.getBinders());
        if (!tileID || !binders) return;
        auto matrix = util::cast<float>(tileMatrix(*tileID));
#if !MLN_RENDER_BACKEND_OPENGL
        // Metal and the others clip z to [0, 1]: the depth the receivers compare is the GL clip z, halved and lifted
        for (int c = 0; c < 4; c++) {
            matrix[c * 4 + 2] = (matrix[c * 4 + 2] + matrix[c * 4 + 3]) * 0.5f;
        }
#endif
        std::optional<RenderTerrain::TerrainData> terrainData;
        if (parameters.terrain && parameters.terrain->isEnabled()) {
            terrainData = parameters.terrain->getTerrainData(tileID->toUnwrapped());
        }
        if (parameters.terrain) {
            drawable.setTexture(
                terrainData ? terrainData->demTexture : parameters.terrain->getPlaceholderDEMTexture(context),
                idShadingCastDEMTexture);
        }
        const shaders::ShadingCastDrawableUBO ubo{
            .matrix = matrix,
            .dem_coords = terrainData ? terrainData->demCoords : std::array<float, 4>{{0, 0, 0, 0}},
            .dem_unpack = parameters.terrain ? parameters.terrain->getDEMUnpackVector()
                                             : std::array<float, 4>{{0, 0, 0, 0}},
            .dem_dim = terrainData ? terrainData->demDim : 0.0f,
            .dem_exaggeration = parameters.terrain ? parameters.terrain->getExaggeration() : 0.0f,
            .dem_enabled = terrainData ? 1.0f : 0.0f,
            .lit = pass == CastPass::Lit ? 1.0f : 0.0f,
            .base_t = std::get<0>(binders->get<FillExtrusionBase>()->interpolationFactor(zoom)),
            .height_t = std::get<0>(binders->get<FillExtrusionHeight>()->interpolationFactor(zoom)),
            .facade_style_t = std::get<0>(binders->get<FillExtrusionFacadeStyle>()->interpolationFactor(zoom)),
            .facade_seed_t = std::get<0>(binders->get<FillExtrusionFacadeSeed>()->interpolationFactor(zoom)),
            .base = constOrDefault<FillExtrusionBase>(evaluated),
            .height = constOrDefault<FillExtrusionHeight>(evaluated),
            .facade_style = constOrDefault<FillExtrusionFacadeStyle>(evaluated),
            .facade_seed = constOrDefault<FillExtrusionFacadeSeed>(evaluated)};
        drawable.mutableUniformBuffers().createOrUpdate(idShadingCastDrawableUBO, &ubo, context);
    });
    group->render(orchestrator, parameters);
}

namespace {

/// The height index's tiles an anchor of `tile` can read: those overlapping it, widened by the furthest reach (an
/// eighth of a tile), with the DEM each holds
std::size_t groundSignature(const TerrainElevationIndex* index, const OverscaledTileID& tile) {
    if (!index) return 1;
    const auto bounds = [](const UnwrappedTileID& id, double margin) {
        const double n = std::exp2(id.canonical.z);
        const double x = id.canonical.x + static_cast<double>(id.wrap) * n;
        return std::array<double, 4>{(x - margin) / n, (id.canonical.y - margin) / n, (x + 1 + margin) / n,
                                     (id.canonical.y + 1 + margin) / n};
    };
    const auto own = bounds(tile.toUnwrapped(), 1.0 / 8);
    const auto overlaps = [&](const UnwrappedTileID& id) {
        const auto b = bounds(id, 0);
        return b[0] < own[2] && b[2] > own[0] && b[1] < own[3] && b[3] > own[1];
    };
    std::size_t seed = util::hash(index->getExaggeration());
    for (const auto& id : index->getMeshTiles()) {
        if (overlaps(id)) util::hash_combine(seed, util::hash(id.canonical.z, id.canonical.x, id.canonical.y, id.wrap));
    }
    for (const auto& dem : index->getTiles()) {
        if (overlaps(dem.id)) {
            util::hash_combine(seed,
                               util::hash(dem.id.canonical.z,
                                          dem.id.canonical.x,
                                          dem.id.canonical.y,
                                          dem.id.wrap,
                                          reinterpret_cast<std::uintptr_t>(dem.grid.get())));
        }
    }
    return seed;
}

} // namespace

bool RenderFillExtrusionLayer::updateGround(const RenderTerrain& terrain, bool cameraMoving) {
    if (!renderTiles || !grounded) return false;
    const auto& index = terrain.getElevationIndex();
    int initialBudget = cameraMoving ? 2 : (1 << 30);
    int refreshBudget = cameraMoving ? 1 : (1 << 30);
    bool deferred = false;
    for (const RenderTile& tile : *renderTiles) {
        const auto* data = getRenderDataForPass(tile, RenderPass::Translucent);
        if (!data || !data->bucket || !data->bucket->hasData()) continue;
        auto& bucket = static_cast<FillExtrusionBucket&>(*data->bucket);
        if (bucket.groundIndex == index.get() && bucket.groundRevision > 0) continue;
        const auto& id = tile.getOverscaledTileID();
        const auto signature = groundSignature(index.get(), id);
        if (bucket.groundRevision == 0 || bucket.groundSignature != signature) {
            const bool isInitial = bucket.groundRevision == 0;
            int& budget = isInitial ? initialBudget : refreshBudget;
            if (budget <= 0) {
                deferred = true;
                continue;
            }
            --budget;
            if (!index) {
                bucket.updateGround([](double, double) -> float { return 0.0f; });
            } else {
                const double invN = 1.0 / std::exp2(id.canonical.z);
                const double invExtentN = invN / util::EXTENT;
                const double originX = (id.canonical.x + static_cast<double>(id.wrap) * std::exp2(id.canonical.z)) * invN;
                const double originY = id.canonical.y * invN;
                TerrainElevationIndex::WorldSampler sampler(*index);
                bucket.updateGround([&](double x, double y) -> float {
                    return static_cast<float>(sampler.sample(originX + x * invExtentN, originY + y * invExtentN).value_or(0.0));
                });
            }
        }
        bucket.groundIndex = index.get();
        bucket.groundSignature = signature;
    }
    return deferred;
}

void RenderFillExtrusionLayer::uploadCasts(gfx::UploadPass& uploadPass) {
    for (auto& group : castGroups) {
        if (group) group->upload(uploadPass);
    }
}

} // namespace mln
