#pragma once

#include <mln/gfx/drawable.hpp>
#include <mln/gfx/offscreen_texture.hpp>
#include <mln/gfx/uniform_buffer.hpp>
#include <mln/map/shading_options.hpp>
#include <mln/shading/sun_light.hpp>
#include <mln/tile/tile_id.hpp>
#include <mln/util/chrono.hpp>

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace mln {

namespace gfx {
class Context;
class ShaderRegistry;
class UploadPass;
} // namespace gfx

class LayerGroupBase;
class PaintParameters;
class RenderFillExtrusionLayer;
class RenderObjectLayer;
class RenderOrchestrator;
class RenderTree;

class RenderShading;

/// What casts into the shading's maps besides the extrusion layers (the web's `shadowCasters`): the 3D objects.
class ShadingCaster {
public:
    virtual ~ShadingCaster() = default;
    virtual bool hasCasts() const = 0;
    /// What its casts depend on, folded into the maps' keys
    virtual void castKey(std::vector<double>&) const = 0;
    /// Draw into the sun's depth (`sun`) or the overhead coverage, through the map's matrix from mercator units (z
    /// too); `least` is the height in mercator units below which a batch is left out
    virtual void drawCast(bool sun, RenderOrchestrator&, PaintParameters&, const shading::Mat4& toClip, double least) = 0;
    virtual void uploadCasts(gfx::UploadPass&) = 0;
    /// Draw the light its lamps throw on the ground into the lamplight, from overhead, through the map's matrix from
    /// mercator units: added together, in each lamp's colour
    virtual void drawLights(RenderOrchestrator&, PaintParameters&, const shading::Mat4& /*toClip*/) {}
    /// The frame's maps are known: take the sun's matrix, the maps and the receivers' uniforms
    virtual void receive(gfx::Context&, const RenderShading&) = 0;
};

/// The map's shading (the web fork's `Shading`): a sun shadow map, a ground occlusion and a lamplight map, drawn from
/// the fill-extrusion layers marked `fill-extrusion-cast-shadows` and read by those layers, the terrain and the flat
/// ground. Each map covers a square of ground that holds still while the camera moves, and is drawn again only when
/// what it shows changes.
class RenderShading {
public:
    RenderShading();
    ~RenderShading();

    void setOptions(std::shared_ptr<const ShadingOptions>);

    /// Ready the frame, after the layers have updated and before their tweakers run: which layers cast, the maps'
    /// regions and keys, the receivers' uniforms.
    void prepare(gfx::Context&, gfx::ShaderRegistry&, PaintParameters&, const RenderTree&);
    void upload(gfx::UploadPass&);
    /// Draw the maps whose keys changed, before the main passes
    void renderMaps(RenderOrchestrator&, PaintParameters&);
    /// Lay the shading on flat ground, in the main pass just before `getGroundLayer()`; terrain is shaded as drawn
    void drawGround(PaintParameters&);

    /// Whether extrusions of this layer are drawn shaded this frame
    bool shades(const std::string& layerID) const;
    /// Whether anything is laid on the ground this frame
    bool shadesGround() const;
    /// The layer the flat ground's shading goes under: the bottom-most that casts. Empty with terrain on.
    const std::string& getGroundLayer() const { return groundLayer; }

    /// The receivers' uniforms; `shaded` for a layer whose extrusions are shaded
    const gfx::UniformBufferPtr& getUniformBuffer(bool shaded) const { return shaded ? shadedUBO : plainUBO; }
    /// The maps, or stand-ins that read as no shading
    const gfx::Texture2DPtr& getSunTexture() const;
    const gfx::Texture2DPtr& getOcclusionTexture() const;
    const gfx::Texture2DPtr& getLightsTexture() const;
    /// The sun's view this frame, from mercator units (z too), if there is one
    const shading::SunLight* getSunLight() const { return frame ? &frame->light : nullptr; }
    /// From mercator units into the lamplight's texture coordinates this frame, if it is drawn
    const shading::Mat4* getLightsUV() const { return lights ? &lights->uv : nullptr; }
    /// From mercator units into the ground occlusion's texture coordinates this frame, if it is drawn
    const shading::Mat4* getOcclusionUV() const { return occlusion ? &occlusion->uv : nullptr; }
    /// How strong the lamplight is this frame: 0 by day or without it
    double getLightStrength() const { return lightStrength; }
    /// From a tile's units (z in metres) into the sun's clip space, and into the ground textures; identity with none
    std::array<float, 16> sunMatrix(const OverscaledTileID&) const;
    std::array<float, 16> occlusionMatrix(const OverscaledTileID&) const;

    /// How many times each map has been drawn: a camera move alone should add to none
    struct Drawn {
        uint64_t sun = 0;
        uint64_t occlusion = 0;
        uint64_t lights = 0;
    };
    const Drawn& getDrawn() const { return drawn; }
    bool hasDeferredWork() const { return deferred; }

private:
    struct Target {
        std::unique_ptr<gfx::OffscreenTexture> texture;
        uint32_t size = 0;
    };
    struct SunFrame {
        shading::SunLight light;
        shading::Region region;
        uint32_t size = 0;
    };
    struct GroundMap {
        shading::Region region;
        shading::Mat4 uv{};
        shading::Mat4 overhead{};
        double radius = 0;
        double sigma = 0;
    };
    using Key = std::vector<double>;

    void ensureResources(gfx::Context&, gfx::ShaderRegistry&);
    void updateUniforms(gfx::Context&, const PaintParameters&);
    void castKey(Key&, double zoom, const PaintParameters&) const;
    void drawCasts(int pass, RenderOrchestrator&, PaintParameters&, const std::function<shading::Mat4(const OverscaledTileID&)>&);
    void blur(RenderOrchestrator&, PaintParameters&, const gfx::Texture2DPtr& source, std::array<Target, 2>& targets,
              std::array<gfx::Drawable*, 2>& drawables, double sigma);
    double groundOpacity() const;

    std::shared_ptr<const ShadingOptions> options;

    // This frame
    bool active = false;
    double zoom = 0;
    double pitch = 0;
    double fade = 0;
    double lightStrength = 0;
    std::string groundLayer;
    std::vector<std::reference_wrapper<RenderFillExtrusionLayer>> castLayers;
    std::vector<std::reference_wrapper<ShadingCaster>> casters;
    std::optional<SunFrame> frame;
    std::optional<GroundMap> occlusion;
    std::optional<GroundMap> lights;
    std::optional<SunFrame> bakedFrame;
    std::optional<GroundMap> bakedOcclusion;
    std::optional<GroundMap> bakedLights;
    TimePoint lastSunBake{};
    TimePoint lastOverheadBake{};
    TimePoint lastCameraMoveTime{};
    bool cameraEverMoved = false;
    double lastCamLat = std::numeric_limits<double>::quiet_NaN();
    double lastCamLng = 0;
    double lastCamZoom = 0;
    double lastCamPitch = 0;
    double lastCamBearing = 0;
    bool drawSun = false;
    bool drawOcclusion = false;
    bool drawLights = false;
    bool deferred = false;
    bool placeholdersCleared = false;
    std::optional<shading::Region> groundRegion;

    Key sunKey, occlusionKey, lightsKey;
    Drawn drawn;

    Target sunTarget;
    Target coverage;
    std::array<Target, 2> blurred;
    Target lamps;
    std::array<Target, 2> lit;
    Target emptySun;
    Target emptyColor;

    gfx::UniformBufferPtr shadedUBO;
    gfx::UniformBufferPtr plainUBO;
    gfx::ShaderProgramBasePtr blurShader;
    gfx::ShaderProgramBasePtr groundShader;
    // The quads, owned by one plain group: the blur passes and the flat ground
    std::shared_ptr<LayerGroupBase> quadGroup;
    std::array<gfx::Drawable*, 2> occlusionBlur{};
    std::array<gfx::Drawable*, 2> lightsBlur{};
    gfx::Drawable* ground = nullptr;
};

} // namespace mln
