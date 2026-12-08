#pragma once

#include <unordered_map>
#include <mln/renderer/render_pass.hpp>
#include <mln/renderer/render_light.hpp>
#include <mln/renderer/render_source.hpp>
#include <mln/renderer/texture_pool.hpp>
#include <mln/map/mode.hpp>
#include <mln/map/transform_state.hpp>
#include <mln/gfx/depth_mode.hpp>
#include <mln/gfx/stencil_mode.hpp>
#include <mln/gfx/color_mode.hpp>
#include <mln/gfx/scissor_rect.hpp>
#include <mln/util/mat4.hpp>

#include <array>
#include <map>
#include <optional>
#include <unordered_map>

namespace mln {

class UpdateParameters;
class RenderStaticData;
class TransformState;
class ImageManager;
class LineAtlas;
class PatternAtlas;
class UnwrappedTileID;
class RenderShading;
class RenderTerrain;

namespace landmarks {
struct GroundSurfaces;
} // namespace landmarks

namespace terrain {
class TerrainCarver;
} // namespace terrain

namespace decks {
class DeckSurfaceIndex;
} // namespace decks

namespace shaders {
struct GlobalPaintParamsUBO;
} // namespace shaders

namespace gfx {
class Context;
class Drawable;
class RendererBackend;
class CommandEncoder;
class RenderPass;
class ShaderRegistry;
} // namespace gfx

class TransformParameters {
public:
    TransformParameters(const TransformState&);
    mat4 projMatrix;
    mat4 alignedProjMatrix;
    mat4 nearClippedProjMatrix;
    const TransformState state;
};

class PaintParameters {
public:
    PaintParameters(gfx::Context&,
                    float pixelRatio,
                    gfx::RendererBackend&,
                    const EvaluatedLight&,
                    MapMode,
                    MapDebugOptions,
                    TimePoint,
                    const TransformParameters&,
                    RenderStaticData&,
                    LineAtlas&,
                    PatternAtlas&,
                    TexturePool&,
                    uint64_t frameCount,
                    double tileLodMinRadius,
                    double tileLodScale,
                    double tileLodPitchThreshold,
                    TileLodMode tileLodMode,
                    Size renderableSize,
                    const gfx::ScissorRect&,
                    bool captureRenderedFeatures);
    ~PaintParameters();

    gfx::Context& context;
    gfx::RendererBackend& backend;
    std::unique_ptr<gfx::CommandEncoder> encoder;
    std::unique_ptr<gfx::RenderPass> renderPass;

    const TransformParameters& transformParams;
    const TransformState& state;
    const EvaluatedLight& evaluatedLight;

    RenderStaticData& staticData;
    LineAtlas& lineAtlas;
    PatternAtlas& patternAtlas;
    TexturePool& texturePool;

    /// Set when 3D terrain is enabled; used by layer tweakers to bind DEM elevation data
    RenderTerrain* terrain = nullptr;
    /// Where layers carve the terrain (TerrainCarver); render thread
    terrain::TerrainCarver* terrainCarver = nullptr;
    /// The landmarks' lawns, which the drawing landmark layer publishes and the object layers stand on; render thread
    landmarks::GroundSurfaces* landmarkGround = nullptr;
    /// The decks drawn, which the deck layer publishes and the object layers stand on (null while they don't cover);
    /// render thread
    std::shared_ptr<const decks::DeckSurfaceIndex>* deckSurfaces = nullptr;
    /// The shading of the casting extrusions, read by the receivers' tweakers; render thread
    RenderShading* shading = nullptr;

    /// (z, x including wrap, y, 1) of the drape render target currently being
    /// rendered into, zero otherwise; backends without per-pass global uniform
    /// rebinding (Vulkan push constants) deliver it to apply_drape_transform
    /// from here at draw-record time
    std::array<float, 4> currentDrapeTile{{0, 0, 0, 0}};
    /// The same drape target tile as an id; unset outside a drape pass. Clipping masks are
    /// only built for the tiles that overlap it.
    std::optional<UnwrappedTileID> currentDrapeTileID;

    /// Whether two tiles cover common ground: the same tile, or one an ancestor of the other.
    static bool tilesOverlap(const UnwrappedTileID& a, const UnwrappedTileID& b) noexcept {
        return a == b || a.isChildOf(b) || b.isChildOf(a);
    }

    /// Frame-global signature of everything a terrain drape's baked content can
    /// depend on (the set of draped drawable ids, the draped group count, zoom,
    /// and the evaluated-property epoch). Computed once per frame; used to gate the
    /// draped layer groups' tweakers (all-or-nothing, cheap). See Renderer::render.
    std::size_t drapedContentSignature = 0;

    /// Per-drape-target signature, keyed by target tile id: a signature of just the
    /// drawables overlapping that target (plus zoom and the property epoch), built
    /// once per frame in a single pass. RenderTarget::render compares its target's
    /// entry against what the target last baked, so during movement only the targets
    /// whose own content changed re-scan/re-render - not all of them, as the global
    /// signature would force. Owned by the renderer for the frame; null off-terrain.
    const std::map<UnwrappedTileID, std::size_t>* perTargetDrapeSignature = nullptr;
    /// Layer id -> revision of its style (RenderLayer::styleRevision), for drape targets to tell
    /// an app-animated layer (a line-gradient reveal) from unchanged content.
    const std::unordered_map<std::string, std::uintptr_t>* drapeLayerRevisions = nullptr;
    /// Frame's global paint params, read lazily by drape targets only when they actually re-render.
    const shaders::GlobalPaintParamsUBO* globalPaintParams = nullptr;

    RenderPass pass = RenderPass::Opaque;
    MapMode mapMode;
    MapDebugOptions debugOptions;
    TimePoint timePoint;

    float pixelRatio;
    const Size renderableSize;
    std::array<float, 2> pixelsToGLUnits;

    gfx::ShaderRegistry& shaders;

    gfx::DepthMode depthModeForSublayer(uint8_t n, gfx::DepthMaskType) const;
    gfx::DepthMode depthModeFor3D() const;

    /// The top of the 3D layers' depth range [0, size], below the depth slices of `layerGroupCount` 2D layer groups.
    /// Under terrain it is the whole range: the 2D layers are drawn into the terrain's textures, and only the terrain
    /// and the 3D layers write the main depth buffer, so their depths do not depend on how many layers the style has.
    static float depthRangeSizeFor(std::size_t layerGroupCount, bool terrain);
    gfx::ColorMode colorModeForRenderPass() const;

    mat4 matrixForTile(const UnwrappedTileID&, bool aligned = false) const;
    ProjectionData projectionDataForTile(const UnwrappedTileID&, bool aligned = false) const;

    /// The matrix that places a tile's clipping-mask quad where that tile's geometry
    /// actually lands. Outside a drape pass this is `matrixForTile`. Inside one, draped
    /// geometry does not use the camera matrix at all - it uses a tile-local orthographic
    /// matrix plus an affine NDC placement the vertex shader applies from the drawable and
    /// target tile ids (apply_drape_transform), so the mask has to be built the same way or
    /// it would clip against the wrong region.
    mat4 clipMatrixForTile(const UnwrappedTileID&) const;

    // Stencil handling
public:
#if MLN_RENDER_BACKEND_OPENGL
    /// Update cached stencil availability for the currently bound GL framebuffer.
    void updateStencilBufferAvailability();

    /// Whether the current GL render target has a stencil buffer.
    bool renderTargetHasStencilBuffer = true;

    /// Transient GL draw state for the current layer group. GL layer groups reset this from
    /// `renderTargetHasStencilBuffer`, then disable it if clipping-mask setup fails.
    bool stencilClippingAvailable = true;
#endif

    /// @return True when clipping mask state is ready or no update was needed.
    bool renderTileClippingMasks(const RenderTiles&);

    /// Clear the stencil buffer, even if there are no tile masks (for 3D)
    void clearStencil();

    /// Forget the cached tile clipping masks, without touching the stencil buffer.
    /// The cache is keyed only on the tile set, so it has to be dropped whenever the
    /// same tiles would now be placed differently - entering or leaving a drape
    /// target, or moving between drape targets (see clipMatrixForTile).
    void invalidateTileClippingMasks() {
        tileClippingMaskIDs.clear();
        intactClippingMaskIDs.clear();
        lastClippingTiles.clear();
        drapeMaskSource.reset();
        drapeMaskTiles.reset();
    }

    /// @brief Get a stencil mode for rendering constrined to the specified tile ID.
    /// The tile ID must have been present in the set previously passed to `renderTileClippingMasks`
    gfx::StencilMode stencilModeForClipping(const UnwrappedTileID&) const;

    /// @brief Initialize a stencil mode for 3D rendering.
    /// @details Clears the tile stencil masks, so `stencilModeForClipping`
    ///          cannot be used until `renderTileClippingMasks` is called again.
    /// @return The stencil mode, each value is unique.
    gfx::StencilMode stencilModeFor3D();

    /// @brief Give each drawable a 3D stencil mode of its own, clearing the stencil buffer first if they would not all
    ///        fit, so no value handed out before the clear is drawn after it.
    /// @return false, handing out none, when there are more drawables than the buffer holds values: the caller then
    /// takes
    ///         each one's value with `stencilModeFor3D` as it draws it, so a clear falls between two draws.
    bool stencilModesFor3D(std::unordered_map<const gfx::Drawable*, gfx::StencilMode>& modes);

private:
    template <typename TIter>
    using GetTileIDFunc = const UnwrappedTileID& (*)(const typename TIter::value_type&);
    template <typename TIter>
    void renderTileClippingMasks(TIter beg, TIter end, GetTileIDFunc<TIter> unwrap);

    /// The tiles of `tiles` that overlap the current drape target, in the same order.
    /// Cached for the last source, which consecutive layer groups of one source share.
    const RenderTiles& overlappingDrapeTiles(const RenderTiles& tiles);
    RenderTiles drapeMaskSource, drapeMaskTiles;

    // Active stencil refs for the current layer's tiles, intact masks still whole in the stencil,
    // and the ordered tile set from the previous mask setup (for exact-set reuse when tiles overlap).
    std::map<UnwrappedTileID, int32_t> tileClippingMaskIDs;
    std::map<UnwrappedTileID, int32_t> intactClippingMaskIDs;
    std::vector<UnwrappedTileID> lastClippingTiles;
    int32_t nextStencilID = 1;

public:
    uint32_t currentLayer;
    float depthRangeSize = 1.0f;
    uint32_t opaquePassCutoff = 0;
    float symbolFadeChange;
    const uint64_t frameCount;

    static constexpr int numSublayers = 3;
    static constexpr float depthEpsilon = 1.0f / (1 << 16);
    static constexpr int maxStencilValue = 255;

    double tileLodMinRadius;
    double tileLodScale;
    double tileLodPitchThreshold;
    TileLodMode tileLodMode;

    gfx::ScissorRect scissorRect;

    bool captureRenderedFeatures = false;
};

} // namespace mln
