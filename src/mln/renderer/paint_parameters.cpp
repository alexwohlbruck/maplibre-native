#include <mln/renderer/paint_parameters.hpp>

#include <mln/gfx/command_encoder.hpp>
#include <mln/gfx/cull_face_mode.hpp>
#include <mln/gfx/render_pass.hpp>
#include <mln/map/transform_state.hpp>
#include <mln/renderer/layer_tweaker.hpp>
#include <mln/renderer/render_static_data.hpp>
#include <mln/renderer/render_source.hpp>
#include <mln/renderer/render_tile.hpp>
#include <mln/renderer/update_parameters.hpp>
#include <mln/util/constants.hpp>
#include <mln/util/convert.hpp>
#include <mln/util/logging.hpp>
#include <mln/util/mat4.hpp>

#include <algorithm>
#include <cmath>

#if MLN_RENDER_BACKEND_OPENGL
#include <mln/gl/context.hpp>
#include <mln/shaders/gl/legacy/clipping_mask_program.hpp>
#endif

#if MLN_RENDER_BACKEND_WEBGPU
#include <mln/webgpu/context.hpp>
#include <mln/shaders/webgpu/clipping_mask.hpp>
#endif

#if MLN_RENDER_BACKEND_METAL
#include <mln/mtl/context.hpp>
#include <mln/shaders/mtl/clipping_mask.hpp>
#endif // MLN_RENDER_BACKEND_METAL

#if MLN_RENDER_BACKEND_VULKAN
#include <mln/vulkan/render_pass.hpp>
#include <mln/shaders/vulkan/clipping_mask.hpp>
#include <mln/vulkan/context.hpp>
#endif // MLN_RENDER_BACKEND_VULKAN

namespace mln {

namespace {

TransformState withBackendClipPlanes(const TransformState& state) {
#if MLN_RENDER_BACKEND_OPENGL
    return state;
#else
    // Layers project to GL's clip z in [-1, 1] and these backends clip at 0, not -1: move the near
    // plane so that 0 lands on the near distance asked for.
    const auto& nearFarZ = state.getNearFarZ();
    if (!nearFarZ) return state;
    TransformState clipped = state;
    clipped.setNearFarZ(NearFarZ{.nearZ = nearFarZ->nearZ * nearFarZ->farZ / (2 * nearFarZ->farZ - nearFarZ->nearZ),
                                 .farZ = nearFarZ->farZ});
    return clipped;
#endif
}

} // namespace

TransformParameters::TransformParameters(const TransformState& state_)
    : state(withBackendClipPlanes(state_)) {
    // Update the default matrices to the current viewport dimensions.
    state.getProjMatrix(projMatrix, state.getDrawnNearZ());

    // Also compute a projection matrix that aligns with the current pixel grid,
    // taking into account odd viewport sizes.
    state.getProjMatrix(alignedProjMatrix, 1, true);

    // Calculate a second projection matrix with the near plane moved further,
    // to a tenth of the far value, so as not to waste depth buffer precision on
    // very close empty space, for layer types (fill-extrusion) that use the
    // depth buffer to emulate real-world space.
    state.getProjMatrix(nearClippedProjMatrix, std::floor(0.1 * state.getCameraToCenterDistance()));
}

PaintParameters::PaintParameters(gfx::Context& context_,
                                 float pixelRatio_,
                                 gfx::RendererBackend& backend_,
                                 const EvaluatedLight& evaluatedLight_,
                                 MapMode mode_,
                                 MapDebugOptions debugOptions_,
                                 TimePoint timePoint_,
                                 const TransformParameters& transformParams_,
                                 RenderStaticData& staticData_,
                                 LineAtlas& lineAtlas_,
                                 PatternAtlas& patternAtlas_,
                                 TexturePool& texturePool_,
                                 uint64_t frameCount_,
                                 double tileLodMinRadius_,
                                 double tileLodScale_,
                                 double tileLodPitchThreshold_,
                                 TileLodMode tileLodMode_,
                                 Size renderableSize_,
                                 const gfx::ScissorRect& scissorRect_,
                                 bool captureRenderedFeatures_)
    : context(context_),
      backend(backend_),
      encoder(context.createCommandEncoder()),
      transformParams(transformParams_),
      state(transformParams_.state),
      evaluatedLight(evaluatedLight_),
      staticData(staticData_),
      lineAtlas(lineAtlas_),
      patternAtlas(patternAtlas_),
      texturePool(texturePool_),
      mapMode(mode_),
      debugOptions(debugOptions_),
      timePoint(timePoint_),
      pixelRatio(pixelRatio_),
      renderableSize(renderableSize_),
      shaders(*staticData_.shaders),
      frameCount(frameCount_),
      tileLodMinRadius(tileLodMinRadius_),
      tileLodScale(tileLodScale_),
      tileLodPitchThreshold(tileLodPitchThreshold_),
      tileLodMode(tileLodMode_),
      scissorRect(scissorRect_),
      captureRenderedFeatures(captureRenderedFeatures_) {
    pixelsToGLUnits = {{2.0f / state.getSize().width, -2.0f / state.getSize().height}};

    if (state.getViewportMode() == ViewportMode::FlippedY) {
        pixelsToGLUnits[1] *= -1;
    }
}

PaintParameters::~PaintParameters() = default;

#if MLN_RENDER_BACKEND_OPENGL
void PaintParameters::updateStencilBufferAvailability() {
    auto& glContext = static_cast<gl::Context&>(context);
    renderTargetHasStencilBuffer = glContext.hasStencilBuffer();
    stencilClippingAvailable = renderTargetHasStencilBuffer;

    if (!stencilClippingAvailable) {
        glContext.setStencilMode(gfx::StencilMode::disabled());
    }
}
#endif

mat4 PaintParameters::matrixForTile(const UnwrappedTileID& tileID, bool aligned) const {
    return projectionDataForTile(tileID, aligned).mainMatrix;
}

ProjectionData PaintParameters::projectionDataForTile(const UnwrappedTileID& tileID, bool aligned) const {
    return state.getProjectionData(tileID, aligned ? transformParams.alignedProjMatrix : transformParams.projMatrix);
}

mat4 PaintParameters::clipMatrixForTile(const UnwrappedTileID& tileID) const {
    if (currentDrapeTile[3] == 0.0f) {
        return matrixForTile(tileID);
    }

    // Tile-local orthographic matrix, as LayerTweaker::getTileMatrix builds for draped
    // geometry.
    mat4 matrix;
    matrix::ortho(matrix, 0, util::EXTENT, util::EXTENT, 0, 0, 1);

    // Then the placement apply_drape_transform performs in the vertex shader, evaluated
    // here instead. Keep this in sync with _prelude.vertex.glsl.
    const double z = tileID.canonical.z;
    const double x = tileID.canonical.x + tileID.wrap * std::exp2(z);
    const double y = tileID.canonical.y;
    const double k = currentDrapeTile[0] - z;
    const double scale = std::exp2(k);
    double offsetX;
    double offsetY;
    if (k >= 0.0) {
        offsetX = x * scale - currentDrapeTile[1];
        offsetY = y * scale - currentDrapeTile[2];
    } else {
        offsetX = (x - currentDrapeTile[1] * std::exp2(-k)) * scale;
        offsetY = (y - currentDrapeTile[2] * std::exp2(-k)) * scale;
    }

    // clip.xy = clip.xy * scale + (scale - 1 + 2 * offset.x, 1 - scale - 2 * offset.y);
    // the draped ortho matrix gives w = 1, so this is an affine premultiply.
    mat4 affine;
    matrix::identity(affine);
    affine[0] = scale;
    affine[5] = scale;
    affine[12] = scale - 1.0 + 2.0 * offsetX;
    affine[13] = 1.0 - scale - 2.0 * offsetY;
    matrix::multiply(matrix, affine, matrix);

#if !MLN_RENDER_BACKEND_OPENGL
    // Remap clip z from GL's [-1, 1] to Vulkan/Metal/WebGPU's [0, 1], exactly as
    // LayerTweaker::getTileMatrix does for the draped drawable matrix. The tile
    // clipping-mask quad has in_position.z = 0, so matrix::ortho puts its clip z at
    // -1 — behind the near plane on those backends, so the mask is clipped away and no
    // stencil is written. Stencil-tested draped layers (fill, line) then fail the
    // stencil test everywhere and draw nothing over the terrain (a fill/line vector
    // basemap draped on terrain renders blank; color-relief/hillshade, which don't
    // stencil-test, were unaffected). The affine above only touches x/y, so remapping
    // the final matrix's z is equivalent to remapping the ortho.
    matrix::remapClipZToUnitRange(matrix);
#endif

#if MLN_RENDER_BACKEND_VULKAN
    // Vulkan's clipping-mask vertex shader flips y for its framebuffer, but the draped geometry the masks
    // clip is not flipped (applySurfaceTransform returns before its flip when drawing into a drape target).
    // A mask for a tile that fills the target is the same either way; one placed in part of it (a tile of
    // another zoom than the target's) landed mirrored and clipped the tile's content away. Flip here, so
    // the shader's flip puts the mask where the geometry is.
    mat4 flipY;
    matrix::identity(flipY);
    flipY[5] = -1.0;
    matrix::multiply(matrix, flipY, matrix);
#endif

    return matrix;
}

gfx::DepthMode PaintParameters::depthModeForSublayer([[maybe_unused]] uint8_t n, gfx::DepthMaskType mask) const {
    // On the globe, 2D layers are ordered by draw order alone; their Z is the back-hemisphere clip.
    if (currentLayer < opaquePassCutoff || state.isGlobeRendering()) {
        return gfx::DepthMode::disabled();
    }

    // Under terrain the 3D range takes all of it, and the slices fall on the far plane
    const float depth = std::min(1.0f, depthRangeSize + ((1 + currentLayer) * numSublayers + n) * depthEpsilon);
    return gfx::DepthMode{.func = gfx::DepthFunctionType::LessEqual, .mask = mask, .range = {depth, depth}};
}

float PaintParameters::depthRangeSizeFor(std::size_t layerGroupCount, bool terrain) {
    return terrain ? 1.0f : 1 - (layerGroupCount + 2) * numSublayers * depthEpsilon;
}

gfx::DepthMode PaintParameters::depthModeFor3D() const {
    return gfx::DepthMode{.func = gfx::DepthFunctionType::LessEqual,
                          .mask = gfx::DepthMaskType::ReadWrite,
                          .range = {0.0, depthRangeSize}};
}

namespace {

template <typename TIter>
using GetTileIDFunc = const UnwrappedTileID& (*)(const typename TIter::value_type&);

using TileMaskIDMap = std::map<UnwrappedTileID, int32_t>;

bool hasOverlappingTiles(const std::vector<UnwrappedTileID>& ids) {
    for (std::size_t i = 0; i < ids.size(); ++i) {
        for (std::size_t j = i + 1; j < ids.size(); ++j) {
            if (ids[i] != ids[j] && PaintParameters::tilesOverlap(ids[i], ids[j])) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

void PaintParameters::clearStencil() {
    nextStencilID = 1;
    tileClippingMaskIDs.clear();
    intactClippingMaskIDs.clear();
    lastClippingTiles.clear();

#if MLN_RENDER_BACKEND_METAL
    auto& mtlContext = static_cast<mtl::Context&>(context);

    // Metal doesn't have an equivalent of `glClear`, so we clear the buffer by drawing zero over the whole target: the
    // tile quad, stretched from [0, EXTENT] to the clip space edges.
#if !defined(NDEBUG)
    const auto debugGroup = renderPass->createDebugGroup("tile-clip-mask-clear");
#endif

    mat4 wholeTarget;
    matrix::identity(wholeTarget);
    wholeTarget[0] = wholeTarget[5] = 2.0 / util::EXTENT;
    wholeTarget[12] = wholeTarget[13] = -1.0;
    const std::vector<shaders::ClipUBO> tileUBO = {
        shaders::ClipUBO{.matrix = util::cast<float>(wholeTarget), .stencil_ref = 0, .pad1 = 0, .pad2 = 0, .pad3 = 0}};
    mtlContext.renderTileClippingMasks(*renderPass, staticData, tileUBO);
    context.renderingStats().stencilClears++;
#elif MLN_RENDER_BACKEND_VULKAN
    const auto& vulkanRenderPass = static_cast<vulkan::RenderPass&>(*renderPass);
    vulkanRenderPass.clearStencil();

    context.renderingStats().stencilClears++;
#elif MLN_RENDER_BACKEND_WEBGPU
    // The render pass clears the stencil only where it begins; within it, draw zero over the zoom 0 tile, as Metal
    // does.
    auto& webgpuContext = static_cast<webgpu::Context&>(context);
    if (state.isGlobeRendering()) {
        const std::vector<gfx::GlobeClipMask> masks = {
            {.projection = LayerTweaker::toProjectionUBO(projectionDataForTile({0, 0, 0})),
             .stencilRef = 0,
             .tile = CanonicalTileID(0, 0, 0)}};
        webgpuContext.renderGlobeTileClippingMasks(*renderPass, staticData, masks);
    } else {
        const std::vector<shaders::ClipUBO> tileUBO = {shaders::ClipUBO{
            .matrix = util::cast<float>(matrixForTile({0, 0, 0})), .stencil_ref = 0, .pad1 = 0, .pad2 = 0, .pad3 = 0}};
        webgpuContext.renderTileClippingMasks(*renderPass, staticData, tileUBO);
    }
    context.renderingStats().stencilClears++;
#elif MLN_RENDER_BACKEND_OPENGL
    context.clearStencilBuffer(0b00000000);
#endif
}

const RenderTiles& PaintParameters::overlappingDrapeTiles(const RenderTiles& tiles) {
    if (tiles != drapeMaskSource) {
        std::vector<std::reference_wrapper<const RenderTile>> overlapping;
        for (const auto& tile : *tiles) {
            if (tilesOverlap(tile.get().id, *currentDrapeTileID)) {
                overlapping.push_back(tile);
            }
        }
        context.renderingStats().numDrapeMasksSkipped += static_cast<int>(tiles->size() - overlapping.size());
        drapeMaskSource = tiles;
        drapeMaskTiles = std::make_shared<const std::vector<std::reference_wrapper<const RenderTile>>>(
            std::move(overlapping));
    }
    return drapeMaskTiles;
}

bool PaintParameters::renderTileClippingMasks(const RenderTiles& sourceTiles) {
    // A drape target is only drawn into by the tiles that overlap it; the masks of the rest
    // would land outside the target.
    const bool drape = currentDrapeTileID && sourceTiles;
    const RenderTiles& renderTiles = drape ? overlappingDrapeTiles(sourceTiles) : sourceTiles;

    if (!renderTiles || renderTiles->empty()) {
        return true;
    }

    // Collect unique tile areas in draw order.
    std::vector<UnwrappedTileID> uniqueTiles;
    uniqueTiles.reserve(renderTiles->size());
    for (const auto& tileRef : *renderTiles) {
        const auto& tileID = tileRef.get().id;
        if (std::ranges::find(uniqueTiles, tileID) == uniqueTiles.end()) {
            uniqueTiles.push_back(tileID);
        }
    }

    if (!tileClippingMaskIDs.empty() && lastClippingTiles == uniqueTiles) {
        return true;
    }

    std::vector<UnwrappedTileID> missing;
    for (const auto& tileID : uniqueTiles) {
        if (!intactClippingMaskIDs.contains(tileID)) {
            missing.push_back(tileID);
        }
    }

    if (missing.empty()) {
        tileClippingMaskIDs.clear();
        for (const auto& tileID : uniqueTiles) {
            tileClippingMaskIDs.emplace(tileID, intactClippingMaskIDs.at(tileID));
        }
        lastClippingTiles = std::move(uniqueTiles);
        return true;
    }

    if (!renderPass) {
        return false;
    }

    const bool globe = state.isGlobeRendering();
    // Overlapping tiles and subdivided globe masks depend on draw order, so redraw the whole set.
    std::vector<UnwrappedTileID> toDraw;
    if (globe || hasOverlappingTiles(uniqueTiles)) {
        toDraw = uniqueTiles;
    } else {
        toDraw = std::move(missing);
    }

    // If the stencil value will overflow, clear the target and redraw the full tile set.
    if (nextStencilID + static_cast<int32_t>(toDraw.size()) > maxStencilValue) {
        clearStencil();
        toDraw = uniqueTiles;
    }
    if (!globe) {
        context.releaseGlobeClipMasks();
    }

    std::map<UnwrappedTileID, int32_t> drawnIDs;
    const auto assignStencilID = [&](const UnwrappedTileID& tileID) -> int32_t {
        // Evict any intact mask whose area overlaps the tile we are about to draw over.
        for (auto it = intactClippingMaskIDs.begin(); it != intactClippingMaskIDs.end();) {
            if (tilesOverlap(it->first, tileID)) {
                it = intactClippingMaskIDs.erase(it);
            } else {
                ++it;
            }
        }
        const int32_t stencilID = nextStencilID++;
        intactClippingMaskIDs.emplace(tileID, stencilID);
        drawnIDs.emplace(tileID, stencilID);
        return stencilID;
    };

#if MLN_RENDER_BACKEND_WEBGPU
    std::vector<shaders::ClipUBO> tileUBOs;
    std::vector<gfx::GlobeClipMask> globeMasks;
    for (const auto& tileID : toDraw) {
        const int32_t stencilID = assignStencilID(tileID);
        if (globe) {
            globeMasks.push_back({.projection = LayerTweaker::toProjectionUBO(projectionDataForTile(tileID)),
                                  .stencilRef = static_cast<uint32_t>(stencilID),
                                  .tile = tileID.canonical});
            continue;
        }
        if (tileUBOs.empty()) {
            tileUBOs.reserve(toDraw.size());
        }
        tileUBOs.emplace_back(shaders::ClipUBO{/* .matrix = */ util::cast<float>(clipMatrixForTile(tileID)),
                                               /* .stencil_ref = */ static_cast<uint32_t>(stencilID),
                                               /* .pad1 = */ 0,
                                               /* .pad2 = */ 0,
                                               /* .pad3 = */ 0});
    }

    if (!tileUBOs.empty() || !globeMasks.empty()) {
#if !defined(NDEBUG)
        const auto debugGroup = renderPass->createDebugGroup("tile-clip-masks");
#endif

        auto& webgpuContext = static_cast<webgpu::Context&>(context);
        if (globe) {
            webgpuContext.renderGlobeTileClippingMasks(*renderPass, staticData, globeMasks);
        } else {
            webgpuContext.renderTileClippingMasks(*renderPass, staticData, tileUBOs);
        }
        webgpuContext.renderingStats().stencilUpdates++;
    }
#elif MLN_RENDER_BACKEND_METAL
    std::vector<shaders::ClipUBO> tileUBOs;
    std::vector<gfx::GlobeClipMask> globeMasks;
    for (const auto& tileID : toDraw) {
        const int32_t stencilID = assignStencilID(tileID);
        if (globe) {
            globeMasks.push_back({.projection = LayerTweaker::toProjectionUBO(projectionDataForTile(tileID)),
                                  .stencilRef = static_cast<uint32_t>(stencilID),
                                  .tile = tileID.canonical});
            continue;
        }
        if (tileUBOs.empty()) {
            tileUBOs.reserve(toDraw.size());
        }
        tileUBOs.emplace_back(shaders::ClipUBO{.matrix = util::cast<float>(clipMatrixForTile(tileID)),
                                               .stencil_ref = static_cast<uint32_t>(stencilID),
                                               .pad1 = 0,
                                               .pad2 = 0,
                                               .pad3 = 0});
    }

    if (!tileUBOs.empty() || !globeMasks.empty()) {
#if !defined(NDEBUG)
        const auto debugGroup = renderPass->createDebugGroup("tile-clip-masks");
#endif

        auto& mtlContext = static_cast<mtl::Context&>(context);
        if (globe) {
            mtlContext.renderGlobeTileClippingMasks(*renderPass, staticData, globeMasks);
        } else {
            mtlContext.renderTileClippingMasks(*renderPass, staticData, tileUBOs);
        }

        mtlContext.renderingStats().stencilUpdates++;
    }

#elif MLN_RENDER_BACKEND_VULKAN
    std::vector<shaders::ClipUBO> tileUBOs;
    std::vector<gfx::GlobeClipMask> globeMasks;
    for (const auto& tileID : toDraw) {
        const uint32_t stencilID = static_cast<uint32_t>(assignStencilID(tileID));
        if (globe) {
            globeMasks.push_back({.projection = LayerTweaker::toProjectionUBO(projectionDataForTile(tileID)),
                                  .stencilRef = stencilID,
                                  .tile = tileID.canonical});
            continue;
        }
        if (tileUBOs.empty()) {
            tileUBOs.reserve(toDraw.size());
        }
        tileUBOs.emplace_back(shaders::ClipUBO{.matrix = clipMatrixForTile(tileID), .stencil_ref = stencilID});
    }

    if (!tileUBOs.empty() || !globeMasks.empty()) {
#if !defined(NDEBUG)
        const auto debugGroup = renderPass->createDebugGroup("tile-clip-masks");
#endif

        auto& vulkanContext = static_cast<vulkan::Context&>(context);
        if (globe) {
            vulkanContext.renderGlobeTileClippingMasks(*renderPass, staticData, globeMasks);
        } else {
            vulkanContext.renderTileClippingMasks(*renderPass, staticData, tileUBOs);
        }
        vulkanContext.renderingStats().stencilUpdates++;
    }

#elif MLN_RENDER_BACKEND_OPENGL
    if (globe) {
        std::vector<gfx::GlobeClipMask> globeMasks;
        globeMasks.reserve(toDraw.size());
        for (const auto& tileID : toDraw) {
            const int32_t stencilID = assignStencilID(tileID);
            globeMasks.push_back({.projection = LayerTweaker::toProjectionUBO(projectionDataForTile(tileID)),
                                  .stencilRef = static_cast<uint32_t>(stencilID),
                                  .tile = tileID.canonical});
        }
        if (!globeMasks.empty()) {
            auto& glContext = static_cast<gl::Context&>(context);
            if (!glContext.renderGlobeTileClippingMasks(*this, staticData, globeMasks)) {
                invalidateTileClippingMasks();
                return false;
            }
            glContext.renderingStats().stencilUpdates++;
        }
        tileClippingMaskIDs = std::move(drawnIDs);
        lastClippingTiles = std::move(uniqueTiles);
        return true;
    }

    auto program = staticData.shaders->getLegacyGroup().get<ClippingMaskProgram>();

    if (!program) {
        return false;
    }

    const style::Properties<>::PossiblyEvaluated properties{};
    const ClippingMaskProgram::Binders paintAttributeData(properties, 0);

    for (const auto& tileID : toDraw) {
        const int32_t stencilID = assignStencilID(tileID);

        if (!program->draw(context,
                           *renderPass,
                           gfx::Triangles(),
                           gfx::DepthMode::disabled(),
                           gfx::StencilMode{.test = gfx::StencilMode::Always{},
                                            .ref = stencilID,
                                            .mask = 0b11111111,
                                            .fail = gfx::StencilOpType::Keep,
                                            .depthFail = gfx::StencilOpType::Keep,
                                            .pass = gfx::StencilOpType::Replace},
                           gfx::ColorMode::disabled(),
                           gfx::CullFaceMode::disabled(),
                           *staticData.quadTriangleIndexBuffer,
                           staticData.clippingMaskSegments,
                           ClippingMaskProgram::computeAllUniformValues(
                               ClippingMaskProgram::LayoutUniformValues{
                                   uniforms::matrix::Value(clipMatrixForTile(tileID)),
                               },
                               paintAttributeData,
                               properties,
                               static_cast<float>(state.getZoom())),
                           ClippingMaskProgram::computeAllAttributeBindings(
                               *staticData.tileVertexBuffer, paintAttributeData, properties),
                           "clipping/" + util::toString(stencilID))) {
            invalidateTileClippingMasks();
            return false;
        }
    }
    static_cast<gl::Context&>(context).renderingStats().stencilUpdates++;
#endif // MLN_RENDER_BACKEND_OPENGL

    tileClippingMaskIDs.clear();
    for (const auto& tileID : uniqueTiles) {
        if (auto it = drawnIDs.find(tileID); it != drawnIDs.end()) {
            tileClippingMaskIDs.emplace(tileID, it->second);
        } else {
            tileClippingMaskIDs.emplace(tileID, intactClippingMaskIDs.at(tileID));
        }
    }
    lastClippingTiles = std::move(uniqueTiles);

    if (currentDrapeTileID) {
        context.renderingStats().numDrapeMasksDrawn += static_cast<int>(toDraw.size());
    }
    return true;
}

gfx::StencilMode PaintParameters::stencilModeForClipping(const UnwrappedTileID& tileID) const {
    auto it = tileClippingMaskIDs.find(tileID);
    assert(it != tileClippingMaskIDs.end());
    const int32_t id = it != tileClippingMaskIDs.end() ? it->second : 0b00000000;
    return gfx::StencilMode{.test = gfx::StencilMode::Equal{0b11111111},
                            .ref = id,
                            .mask = 0b00000000,
                            .fail = gfx::StencilOpType::Keep,
                            .depthFail = gfx::StencilOpType::Keep,
                            .pass = gfx::StencilOpType::Replace};
}

gfx::StencilMode PaintParameters::stencilModeFor3D() {
    if (nextStencilID + 1 > maxStencilValue) {
        clearStencil();
    }

    // We're potentially destroying the stencil clipping mask in this pass. That
    // means we'll have to recreate it for the next source if any.
    tileClippingMaskIDs.clear();
    intactClippingMaskIDs.clear();
    lastClippingTiles.clear();

    const int32_t id = nextStencilID++;
    return gfx::StencilMode{.test = gfx::StencilMode::NotEqual{0b11111111},
                            .ref = id,
                            .mask = 0b11111111,
                            .fail = gfx::StencilOpType::Keep,
                            .depthFail = gfx::StencilOpType::Keep,
                            .pass = gfx::StencilOpType::Replace};
}

bool PaintParameters::stencilModesFor3D(std::unordered_map<const gfx::Drawable*, gfx::StencilMode>& modes) {
    if (modes.size() >= maxStencilValue) {
        return false;
    }
    if (nextStencilID + modes.size() > maxStencilValue) {
        clearStencil();
    }
    for (auto& [drawable, mode] : modes) {
        mode = stencilModeFor3D();
    }
    return true;
}

gfx::ColorMode PaintParameters::colorModeForRenderPass() const {
    if (debugOptions & MapDebugOptions::Overdraw) {
        constexpr float overdraw = 1.0f / 8.0f;
        return gfx::ColorMode{
            .blendFunction = gfx::ColorMode::Add{.srcFactor = gfx::ColorBlendFactorType::ConstantColor,
                                                 .dstFactor = gfx::ColorBlendFactorType::One},
            .blendColor = Color{overdraw, overdraw, overdraw, 0.0f},
            .mask = gfx::ColorMode::Mask{.r = true, .g = true, .b = true, .a = true}};
    } else if (pass == RenderPass::Translucent) {
        return gfx::ColorMode::alphaBlended();
    } else {
        return gfx::ColorMode::unblended();
    }
}

} // namespace mln
