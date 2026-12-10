#include <mln/tile/geometry_tile.hpp>

#include <mln/actor/scheduler.hpp>
#include <mln/geometry/feature_index.hpp>
#include <mln/style/layers/custom_layer.hpp>
#include <mln/renderer/layers/render_custom_layer.hpp>
#include <mln/map/tile_projector.hpp>
#include <mln/map/transform_state.hpp>
#include <mln/renderer/buckets/symbol_bucket.hpp>
#include <mln/renderer/layers/render_background_layer.hpp>
#include <mln/renderer/layers/render_symbol_layer.hpp>
#include <mln/renderer/query.hpp>
#include <mln/renderer/render_source.hpp>
#include <mln/renderer/tile_parameters.hpp>
#include <mln/renderer/tile_render_data.hpp>
#include <mln/style/layer_impl.hpp>
#include <mln/style/layers/background_layer.hpp>
#include <mln/renderer/buckets/symbol_bucket.hpp>
#include <mln/tile/geometry_tile_data.hpp>
#include <mln/tile/geometry_tile_worker.hpp>
#include <mln/tile/tile_observer.hpp>
#include <mln/util/containers.hpp>
#include <mln/util/error_sink.hpp>
#include <mln/util/instrumentation.hpp>
#include <mln/util/logging.hpp>
#include <mln/util/projection.hpp>
#include <mln/util/thread_pool.hpp>
#include <mln/gfx/upload_pass.hpp>

#include <cmath>
#include <limits>
#include <utility>

namespace mln {

LayerRenderData* GeometryTile::LayoutResult::getLayerRenderData(const style::Layer::Impl& layerImpl) {
    MLN_TRACE_FUNC();
    MLN_ZONE_STR(layerImpl.id);

    auto it = layerRenderData.find(layerImpl.id);
    if (it == layerRenderData.end()) {
        return nullptr;
    }
    LayerRenderData& result = it->second;
    if (result.layerProperties->baseImpl->getTypeInfo() != layerImpl.getTypeInfo()) {
        // Layer data might be outdated, see issue #12432.
        return nullptr;
    }
    return &result;
}

void applyUpdatedImage(gfx::ImageAtlas& imageAtlas,
                       const ImageManager& imageManager,
                       bool icons,
                       const std::string& imageId,
                       int32_t imageVersion,
                       const ImagePosition& imagePos) {
    int32_t texHandleId = imageAtlas.generateUniqueId(imageId, imagePos.imageSize());
    auto texVersion = imageAtlas.dynamicTexture->getVersion(texHandleId);
    if (imageVersion <= texVersion) {
        return;
    }

    const auto updatedImage = imageManager.getSharedImage(imageId);
    if (updatedImage == nullptr) {
        return;
    }

    if (auto texHandle = imageAtlas.dynamicTexture->getTexHandle(texHandleId)) {
        if (icons) {
            imageAtlas.uploadIcon(*updatedImage, *texHandle);
        } else {
            imageAtlas.uploadPattern(*updatedImage, *texHandle);
        }
    }
}

void updateImages(gfx::ImageAtlas& imageAtlas,
                  const ImageManager& imageManager,
                  bool icons,
                  std::uint64_t lastRevision) {
    const auto& imagePositions = icons ? imageAtlas.iconPositions : imageAtlas.patternPositions;
    if (imagePositions.empty()) {
        return;
    }

    const auto& recent = imageManager.getRecentImageUpdates();
    if (lastRevision > 0 && !recent.empty() && lastRevision + 1 >= imageManager.getOldestRecentImageRevision()) {
        for (const auto& [rev, imageId] : recent) {
            if (rev <= lastRevision) continue;
            const auto posIt = imagePositions.find(imageId);
            if (posIt == imagePositions.end()) continue;
            const auto verIt = imageManager.updatedImageVersions.find(imageId);
            if (verIt == imageManager.updatedImageVersions.end()) continue;
            applyUpdatedImage(imageAtlas, imageManager, icons, imageId, verIt->second, posIt->second);
        }
        return;
    }

    if (imagePositions.size() <= imageManager.updatedImageVersions.size()) {
        for (const auto& [imageId, imagePos] : imagePositions) {
            const auto verIt = imageManager.updatedImageVersions.find(imageId);
            if (verIt != imageManager.updatedImageVersions.end()) {
                applyUpdatedImage(imageAtlas, imageManager, icons, imageId, verIt->second, imagePos);
            }
        }
        return;
    }

    for (const auto& [imageId, imageVersion] : imageManager.updatedImageVersions) {
        const auto posIt = imagePositions.find(imageId);
        if (posIt != imagePositions.end()) {
            applyUpdatedImage(imageAtlas, imageManager, icons, imageId, imageVersion, posIt->second);
        }
    }
}

class GeometryTileRenderData final : public TileRenderData {
public:
    GeometryTileRenderData(std::shared_ptr<GeometryTile::LayoutResult> layoutResult_,
                           std::shared_ptr<TileAtlasTextures> atlasTextures_)
        : TileRenderData(std::move(atlasTextures_)),
          layoutResult(std::move(layoutResult_)) {}

private:
    // TileRenderData overrides.
    std::optional<ImagePosition> getPattern(const std::string&) const override;
    const LayerRenderData* getLayerRenderData(const style::Layer::Impl&) const override;
    Bucket* getBucket(const style::Layer::Impl&) const override;
    void upload(gfx::UploadPass&) override;
    void prepare(const SourcePrepareParameters&) override;

    std::shared_ptr<GeometryTile::LayoutResult> layoutResult;
    std::uint64_t lastImageUpdateRevision = 0;
};

using namespace style;

std::optional<ImagePosition> GeometryTileRenderData::getPattern(const std::string& pattern) const {
    MLN_TRACE_FUNC();

    if (layoutResult) {
        const auto& patternPositions = layoutResult->imageAtlas.patternPositions;
        auto it = patternPositions.find(pattern);
        if (it != patternPositions.end()) {
            return it->second;
        }
    }
    return std::nullopt;
}

void GeometryTileRenderData::upload(gfx::UploadPass& uploadPass) {
    MLN_TRACE_FUNC();

    if (!layoutResult) return;

    auto uploadFn = [&](Bucket& bucket) {
        if (bucket.needsUpload()) {
            bucket.upload(uploadPass);
        }
    };

    for (auto& entry : layoutResult->layerRenderData) {
        uploadFn(*entry.second.bucket);
    }

    assert(atlasTextures);

    if (const auto& glyphDynamicTexture = layoutResult->glyphAtlas.dynamicTexture) {
        glyphDynamicTexture->uploadDeferredImages(uploadPass);
        atlasTextures->glyph = glyphDynamicTexture->getTexture();
    }
    if (const auto& imageDynamicTexture = layoutResult->imageAtlas.dynamicTexture) {
        imageDynamicTexture->uploadDeferredImages(uploadPass);
        atlasTextures->icon = imageDynamicTexture->getTexture();
    }
}

void GeometryTileRenderData::prepare(const SourcePrepareParameters& parameters) {
    MLN_TRACE_FUNC();

    if (!layoutResult) return;
    const auto rev = parameters.imageManager.getImageUpdateRevision();
    if (parameters.imageManager.updatedImageVersions.empty() || lastImageUpdateRevision == rev) {
        return;
    }
    updateImages(layoutResult->imageAtlas, parameters.imageManager, true, lastImageUpdateRevision);
    updateImages(layoutResult->imageAtlas, parameters.imageManager, false, lastImageUpdateRevision);
    lastImageUpdateRevision = rev;
}

Bucket* GeometryTileRenderData::getBucket(const Layer::Impl& layer) const {
    const LayerRenderData* data = getLayerRenderData(layer);
    return data ? data->bucket.get() : nullptr;
}

const LayerRenderData* GeometryTileRenderData::getLayerRenderData(const style::Layer::Impl& layerImpl) const {
    return layoutResult ? layoutResult->getLayerRenderData(layerImpl) : nullptr;
}

GeometryTile::LayoutResult::~LayoutResult() {
    if (dynamicTextureAtlas) {
        dynamicTextureAtlas->removeTextures(glyphAtlas.textureHandles, glyphAtlas.dynamicTexture);
        dynamicTextureAtlas->removeTextures(imageAtlas.textureHandles, imageAtlas.dynamicTexture);
        dynamicTextureAtlas.reset();
    }
    glyphAtlas = {};
    imageAtlas = {};
    // Only offload CPU-only featureIndex; buckets in layerRenderData may cache GPU VertexBufferBase handles.
    if (teardownPool && featureIndex) {
        teardownPool->schedule([fi = std::move(featureIndex)] {});
    }
}

/*
   Correlation between GeometryTile and GeometryTileWorker is safeguarded by two
   correlation schemes:

   GeometryTile's 'correlationID' is used for ensuring the tile will be flagged
   as non-pending only when the placement coming from the last operation (as in
   'setData', 'setLayers',  'setShowCollisionBoxes') occurs. This is important
   for still mode rendering as we want to render only when all layout and
   placement operations are completed.

   GeometryTileWorker's 'imageCorrelationID' is used for checking whether an
   image request reply coming from `GeometryTile` is valid. Previous image
   request replies are ignored as they result in incomplete placement attempts
   that could flag the tile as non-pending too early.
 */

GeometryTile::GeometryTile(const OverscaledTileID& id_,
                           std::string sourceID_,
                           const TileParameters& parameters,
                           TileObserver* observer_)
    : Tile(Kind::Geometry, id_, std::move(sourceID_), observer_),
      ImageRequestor(parameters.imageManager),
      threadPool(parameters.threadPool),
      mailbox(std::make_shared<Mailbox>(*Scheduler::GetCurrent())),
      worker(parameters.isUpdateSynchronous,
             parameters.threadPool, // Scheduler reference for the Actor retainer
             OptionalActorRef<GeometryTile>(parameters.isUpdateSynchronous, *this, mailbox),
             parameters.threadPool,
             id_,
             sourceID,
             obsolete,
             parameters.mode,
             parameters.pixelRatio,
             parameters.debugOptions & MapDebugOptions::Collision,
             parameters.dynamicTextureAtlas,
             parameters.glyphManager->getFontFaces(),
             parameters.captureRenderedFeatures,
             observer),
      fileSource(parameters.fileSource),
      glyphManager(parameters.glyphManager),
      imageManager(parameters.imageManager),
      layoutResourceManager(parameters.layoutResourceManager ? parameters.layoutResourceManager
                                                             : std::make_shared<LayoutResourceManager>()),
      mode(parameters.mode),
      showCollisionBoxes(parameters.debugOptions & MapDebugOptions::Collision) {}

GeometryTile::~GeometryTile() {
    MLN_TRACE_FUNC();

    markObsolete();

    glyphManager->removeRequestor(*this);
    imageManager->removeRequestor(*this);
    layoutResourceManager->removeRequestor(*this);

    if (pending) {
        // This tile never finished loading or was abandoned, emit a cancellation event
        observer->onTileAction(id, sourceID, TileOperation::Cancelled);
    }

    if (layoutResult) {
        auto pool = threadPool;
        threadPool.runOnRenderThread(
            [layoutResult_{std::move(layoutResult)}, atlasTextures_{std::move(atlasTextures)}, pool]() mutable {
                if (layoutResult_->dynamicTextureAtlas) {
                    layoutResult_->dynamicTextureAtlas->removeTextures(layoutResult_->glyphAtlas.textureHandles,
                                                                       layoutResult_->glyphAtlas.dynamicTexture);
                    layoutResult_->dynamicTextureAtlas->removeTextures(layoutResult_->imageAtlas.textureHandles,
                                                                       layoutResult_->imageAtlas.dynamicTexture);
                    layoutResult_->dynamicTextureAtlas->removeUnusedDynamicTextures();
                    layoutResult_->dynamicTextureAtlas.reset();
                }
                layoutResult_->glyphAtlas = {};
                layoutResult_->imageAtlas = {};

                // Move uniquely-owned CPU symbol vectors off the render thread while keeping GPU buffer
                // teardown on the GL/Metal context.
                struct DeferredSymbolCPU {
                    std::vector<SymbolInstance> instances;
                    std::vector<SortKeyRange> sortKeyRanges;
                    std::vector<PlacedSymbol> textPlaced;
                    std::vector<PlacedSymbol> iconPlaced;
                    std::vector<PlacedSymbol> sdfIconPlaced;
                };
                std::vector<DeferredSymbolCPU> deferred;
                for (auto& [_, data] : layoutResult_->layerRenderData) {
                    if (data.bucket && data.bucket.use_count() == 1 && data.bucket->isSymbolBucket()) {
                        auto* sb = static_cast<SymbolBucket*>(data.bucket.get());
                        if (!sb->symbolInstances.empty() || !sb->text.placedSymbols.empty() ||
                            !sb->icon.placedSymbols.empty() || !sb->sdfIcon.placedSymbols.empty()) {
                            deferred.push_back({.instances = std::move(sb->symbolInstances),
                                                .sortKeyRanges = std::move(sb->sortKeyRanges),
                                                .textPlaced = std::move(sb->text.placedSymbols),
                                                .iconPlaced = std::move(sb->icon.placedSymbols),
                                                .sdfIconPlaced = std::move(sb->sdfIcon.placedSymbols)});
                        }
                    }
                }
                auto fi = std::move(layoutResult_->featureIndex);
                layoutResult_.reset();
                atlasTextures_.reset();
                if (fi || !deferred.empty()) {
                    auto trash = std::make_shared<std::vector<DeferredSymbolCPU>>(std::move(deferred));
                    pool.schedule([fi = std::move(fi), trash = std::move(trash)] {});
                }
            });
    }
}

void GeometryTile::cancel() {
    markObsolete();
}

void GeometryTile::markObsolete() {
    obsolete = true;
    mailbox->abandon();
}

void GeometryTile::setError(std::exception_ptr err) {
    loaded = true;
    observer->onTileError(*this, std::move(err));
}

void GeometryTile::setData(std::unique_ptr<const GeometryTileData> data_) {
    MLN_TRACE_FUNC();

    if (obsolete) {
        return;
    }

    if (!pending) {
        observer->onTileAction(id, sourceID, TileOperation::StartParse);
    }

    // Mark the tile as pending again if it was complete before to prevent
    // signaling a complete state despite pending parse operations.
    pending = true;

    ++correlationID;
    worker.self().invoke(
        &GeometryTileWorker::setData, std::move(data_), imageManager->getAvailableImages(), correlationID);
}

void GeometryTile::reset() {
    MLN_TRACE_FUNC();

    // If there is pending work, indicate that work has been cancelled.
    // Clear the pending status.
    if (pending) {
        observer->onTileAction(id, sourceID, TileOperation::Cancelled);
        pending = false;
    }

    // Reset the tile to an unloaded state to avoid signaling completion
    // after clearing the tile's pending status.
    loaded = false;

    // Reset the worker to the `NeedsParse` state.
    ++correlationID;
    worker.self().invoke(&GeometryTileWorker::reset, correlationID);
}

std::unique_ptr<TileRenderData> GeometryTile::createRenderData() {
    MLN_TRACE_FUNC();

    return std::make_unique<GeometryTileRenderData>(layoutResult, atlasTextures);
}

void GeometryTile::setLayers(const std::vector<Immutable<LayerProperties>>& layers,
                             std::shared_ptr<const GlobalStateMap> globalState) {
    MLN_TRACE_FUNC();

    // Mark the tile as pending again if it was complete before to prevent
    // signaling a complete state despite pending parse operations.
    if (!pending) {
        pending = true;
        observer->onTileAction(id, sourceID, TileOperation::StartParse);
    }

    std::vector<Immutable<LayerProperties>> impls;
    impls.reserve(layers.size());

    for (const auto& layer : layers) {
        MLN_TRACE_ZONE(layer);
        MLN_ZONE_STR(layer->baseImpl->id);
        // Skip irrelevant layers.
        const auto& layerImpl = *layer->baseImpl;
        assert(layerImpl.getTypeInfo()->source != LayerTypeInfo::Source::NotRequired);
        assert(layerImpl.source == sourceID);
        assert(layerImpl.visibility != VisibilityType::None);
        if (id.overscaledZ < std::floor(layerImpl.minZoom) || id.overscaledZ >= std::ceil(layerImpl.maxZoom)) {
            continue;
        }

        impls.push_back(layer);
    }

    ++correlationID;
    worker.self().invoke(&GeometryTileWorker::setLayers,
                         std::move(impls),
                         std::move(globalState),
                         imageManager->getAvailableImages(),
                         subdivisionGranularity,
                         correlationID);
}

void GeometryTile::setShowCollisionBoxes(const bool showCollisionBoxes_) {
    MLN_TRACE_FUNC();

    if (showCollisionBoxes != showCollisionBoxes_) {
        showCollisionBoxes = showCollisionBoxes_;
        ++correlationID;
        worker.self().invoke(&GeometryTileWorker::setShowCollisionBoxes, showCollisionBoxes, correlationID);
    }
}

void GeometryTile::setSubdivisionGranularity(const SubdivisionGranularitySetting& subdivisionGranularity_) {
    MLN_TRACE_FUNC();

    subdivisionGranularity = subdivisionGranularity_;
}

void GeometryTile::onLayout(std::shared_ptr<LayoutResult>&& result, const uint64_t resultCorrelationID) {
    MLN_TRACE_FUNC();

    loaded = true;
    renderable = true;
    if (resultCorrelationID == correlationID) {
        pending = false;
        observer->onTileAction(id, sourceID, TileOperation::EndParse);
    }

    const ErrorScope errorScope{observer};

    layoutResult = std::move(result);
    if (layoutResult && mode == MapMode::Continuous) {
        layoutResult->teardownPool.emplace(threadPool);
    }
    featureStateVersion = 0;
    if (!atlasTextures) {
        atlasTextures = std::make_shared<TileAtlasTextures>();
    }

    if (layoutResult) {
        for (const auto& data : layoutResult->layerRenderData) {
            if (data.second.bucket) {
                data.second.bucket->check(SYM_GUARD_LOC);
            }
        }
    }

    observer->onTileChanged(*this);

    if (layoutResult) {
        for (const auto& data : layoutResult->layerRenderData) {
            if (data.second.bucket) {
                data.second.bucket->check(SYM_GUARD_LOC);
            }
        }
    }
}

void GeometryTile::setObserver(TileObserver* observer_) {
    Tile::setObserver(observer_);

    worker.self().invoke(&GeometryTileWorker::setObserver, observer);
}

void GeometryTile::onError(std::exception_ptr err, const uint64_t resultCorrelationID) {
    loaded = true;
    if (resultCorrelationID == correlationID) {
        pending = false;
        observer->onTileAction(id, sourceID, TileOperation::Error);
    }
    observer->onTileError(*this, std::move(err));
}

void GeometryTile::onGlyphsAvailable(GlyphMap glyphMap, [[maybe_unused]] HBShapeRequests requests) {
    MLN_TRACE_FUNC();

    HBShapeResults results;
#ifdef MLN_TEXT_SHAPING_HARFBUZZ
    for (auto& fontStackIT : requests) {
        auto fontStack = fontStackIT.first;
        auto& fontTypes = fontStackIT.second;
        for (auto& typesIT : fontTypes) {
            auto type = typesIT.first;
            auto& strs = typesIT.second;

            for (auto& str : strs) {
                std::vector<GlyphID> shapedGlyphIDs;
                std::shared_ptr<std::vector<HBShapeAdjust>> shapedAdjusts =
                    std::make_shared<std::vector<HBShapeAdjust>>();
                glyphManager->hbShaping(str, fontStack, type, shapedGlyphIDs, *shapedAdjusts);
                std::u16string shapedstr;

                shapedstr.reserve(shapedGlyphIDs.size());
                for (auto& glyphID : shapedGlyphIDs) {
                    shapedstr += glyphID.complex.code;

                    auto fontStackHash = FontStackHasher()(fontStack);
                    bool needShape = true;
                    if (glyphMap.contains(fontStackHash)) {
                        auto& glyphs = glyphMap[fontStackHash];
                        if (glyphs.contains(glyphID)) needShape = false;
                    }
                    if (needShape) {
                        auto glyph = glyphManager->getGlyph(fontStack, glyphID);
                        glyphMap[fontStackHash].emplace(glyph->id, glyph);
                    }
                }

                results[fontStack][type][str] = HBShapeResult{shapedstr,
                                                              shapedAdjusts}; //.emplace(str, shapedstr, shapedAdjusts);
            }
        }
    }
#endif // MLN_TEXT_SHAPING_HARFBUZZ
    worker.self().invoke(&GeometryTileWorker::onGlyphsAvailable, std::move(glyphMap), std::move(results));
}

void GeometryTile::onLateGlyphsAvailable() {
    MLN_TRACE_FUNC();

    if (obsolete) {
        return;
    }

    // As in setLayers: the tile is laid out again, and keeps drawing its last layout until then.
    if (!pending) {
        pending = true;
        observer->onTileAction(id, sourceID, TileOperation::StartParse);
    }

    ++correlationID;
    worker.self().invoke(&GeometryTileWorker::onLateGlyphsAvailable, correlationID);
}

void GeometryTile::getGlyphs(GlyphDependencies glyphDependencies) {
    MLN_TRACE_FUNC();

    if (fileSource) {
        glyphManager->getGlyphs(*this, std::move(glyphDependencies), *fileSource);
    }
}

void GeometryTile::onImagesAvailable(ImageMap images,
                                     ImageMap patterns,
                                     ImageVersionMap versionMap,
                                     uint64_t imageCorrelationID) {
    MLN_TRACE_FUNC();

    worker.self().invoke(&GeometryTileWorker::onImagesAvailable,
                         std::move(images),
                         std::move(patterns),
                         std::move(versionMap),
                         imageCorrelationID);
}

void GeometryTile::getImages(ImageRequestPair pair) {
    MLN_TRACE_FUNC();

    imageManager->getImages(*this, std::move(pair));
}

void GeometryTile::onLayoutResourcesAvailable(LayoutResourceMap resources) {
    MLN_TRACE_FUNC();

    worker.self().invoke(&GeometryTileWorker::onLayoutResourcesAvailable, std::move(resources));
}

void GeometryTile::getLayoutResources(LayoutResourceDependencies dependencies) {
    MLN_TRACE_FUNC();

    layoutResourceManager->getResources(*this, dependencies, fileSource.get());
}

std::shared_ptr<FeatureIndex> GeometryTile::getFeatureIndex() const {
    return layoutResult ? layoutResult->featureIndex : nullptr;
}

bool GeometryTile::layerPropertiesUpdated(const Immutable<style::LayerProperties>& layerProperties) {
    MLN_TRACE_FUNC();

    LayerRenderData* renderData = getLayerRenderData(*layerProperties->baseImpl);
    if (!renderData) {
        return false;
    }

    if (renderData->layerProperties != layerProperties &&
        renderData->layerProperties->constantsMask() == layerProperties->constantsMask()) {
        renderData->layerProperties = layerProperties;
    }

    return true;
}

const GeometryTileData* GeometryTile::getData() const {
    if (!layoutResult || !layoutResult->featureIndex) {
        return nullptr;
    }
    return layoutResult->featureIndex->getData();
}

LayerRenderData* GeometryTile::getLayerRenderData(const style::Layer::Impl& layerImpl) {
    MLN_TRACE_FUNC();

    return layoutResult ? layoutResult->getLayerRenderData(layerImpl) : nullptr;
}

bool GeometryTile::hasBucket(const style::Layer::Impl& layerImpl) const {
    const LayerRenderData* data = layoutResult ? layoutResult->getLayerRenderData(layerImpl) : nullptr;
    return data && data->bucket;
}

float GeometryTile::getQueryPadding(const std::unordered_map<std::string, const RenderLayer*>& layers) {
    MLN_TRACE_FUNC();

    float queryPadding = 0;
    for (const auto& pair : layers) {
        const LayerRenderData* data = getLayerRenderData(*pair.second->baseImpl);
        if (data && data->bucket && data->bucket->hasData()) {
            queryPadding = std::max(queryPadding, data->bucket->getQueryRadius(*pair.second));
        }
    }
    return queryPadding;
}

void GeometryTile::queryRenderedFeatures(std::unordered_map<std::string, std::vector<Feature>>& result,
                                         const GeometryCoordinates& queryGeometry,
                                         const TransformState& transformState,
                                         const std::unordered_map<std::string, const RenderLayer*>& layers,
                                         const RenderedQueryOptions& options,
                                         const GlobalStateMap* globalState,
                                         const mat4& projMatrix,
                                         const SourceFeatureState& featureState) {
    MLN_TRACE_FUNC();

    if (!getData()) return;

    const float queryPadding = getQueryPadding(layers);

    const TileProjector projector(
        transformState, id.toUnwrapped(), transformState.getProjectionData(id.toUnwrapped(), projMatrix));

    layoutResult->featureIndex->query(result,
                                      queryGeometry,
                                      transformState,
                                      projector,
                                      util::tileSize_D * id.overscaleFactor(),
                                      std::pow(2, transformState.getZoom() - id.overscaledZ),
                                      options,
                                      globalState,
                                      id.toUnwrapped(),
                                      layers,
                                      queryPadding * transformState.maxPitchScaleFactor(),
                                      featureState);
}

std::optional<std::array<double, 4>> GeometryTile::queryArea(const SourceQueryOptions& options) const {
    if (!options.bounds) return std::nullopt;
    const auto& tile = id.canonical;
    const auto toTile = [&](const LatLng& point) {
        const Point<double> projected = Projection::project(point, static_cast<int32_t>(tile.z));
        return Point<double>{(projected.x - tile.x) * util::EXTENT, (projected.y - tile.y) * util::EXTENT};
    };
    const auto northWest = toTile(options.bounds->northwest());
    const auto southEast = toTile(options.bounds->southeast());
    return std::array<double, 4>{northWest.x, northWest.y, southEast.x, southEast.y};
}

void GeometryTile::queryLayer(std::vector<Feature>& result,
                              const std::string& sourceLayer,
                              const SourceQueryOptions& options,
                              const GlobalStateMap* globalState) {
    const auto* data = getData();
    const auto layer = data ? data->getLayer(sourceLayer) : nullptr;
    if (!layer) return;

    const auto add = [&](std::size_t i) {
        const auto feature = layer->getFeature(i);
        if (options.filter &&
            !(*options.filter)(
                style::expression::EvaluationContext{static_cast<float>(id.overscaledZ), feature.get()}.withGlobalState(
                    globalState))) {
            return;
        }
        result.emplace_back(convertFeature(*feature, id.canonical));
    };

    const auto area = queryArea(options);
    if (!area) {
        for (std::size_t i = 0; i < layer->featureCount(); i++) add(i);
        return;
    }
    if (areaIndexedData != data) {
        areaIndexes.clear();
        areaIndexedData = data;
    }
    auto index = areaIndexes.find(sourceLayer);
    if (index == areaIndexes.end()) index = areaIndexes.emplace(sourceLayer, FeatureAreaIndex(*layer)).first;
    for (const auto i : index->second.query(*area)) add(i);
}

void GeometryTile::querySourceFeatures(std::vector<Feature>& result,
                                       const SourceQueryOptions& options,
                                       const GlobalStateMap* globalState) {
    MLN_TRACE_FUNC();

    // Data not yet available, or tile is empty
    if (!getData()) {
        return;
    }

    // No source layers, specified, nothing to do
    if (!options.sourceLayers) {
        Log::Warning(Event::General, "At least one sourceLayer required");
        return;
    }

    for (const auto& sourceLayer : *options.sourceLayers) {
        queryLayer(result, sourceLayer, options, globalState);
    }
}

bool GeometryTile::holdForFade() const {
    return mode == MapMode::Continuous &&
           (fadeState == FadeState::NeedsFirstPlacement || fadeState == FadeState::NeedsSecondPlacement);
}

void GeometryTile::markRenderedIdeal() {
    fadeState = FadeState::Loaded;
}
void GeometryTile::markRenderedPreviously() {
    if (fadeState == FadeState::Loaded) {
        fadeState = FadeState::NeedsFirstPlacement;
    }
}
void GeometryTile::performedFadePlacement() {
    if (fadeState == FadeState::NeedsFirstPlacement) {
        fadeState = FadeState::NeedsSecondPlacement;
    } else if (fadeState == FadeState::NeedsSecondPlacement) {
        fadeState = FadeState::CanRemove;
    }
}

void GeometryTile::setFeatureState(const LayerFeatureStates& states) {
    MLN_TRACE_FUNC();

    const auto layers = getData();
    if ((layers == nullptr) || states.empty() || !layoutResult) {
        return;
    }

    mln::unordered_map<std::string_view, std::unique_ptr<GeometryTileLayer>> parsedLayers;
    for (auto& layerIdToLayerRenderData = layoutResult->layerRenderData;
         auto& [layerID, renderData] : layerIdToLayerRenderData) {
        const std::string& sourceLayerId = renderData.layerProperties->baseImpl->sourceLayer;
        const auto entry = states.find(sourceLayerId);
        if (entry == states.end() || entry->second.empty()) {
            continue;
        }
        const auto bucket = renderData.bucket;
        if (!bucket || !bucket->hasData()) {
            continue;
        }
        auto [it, inserted] = parsedLayers.try_emplace(sourceLayerId);
        if (inserted) {
            it->second = layers->getLayer(sourceLayerId);
        }
        if (it->second) {
            bucket->update(entry->second, *it->second, layerID, layoutResult->imageAtlas.patternPositions);
        }
    }
}

} // namespace mln
