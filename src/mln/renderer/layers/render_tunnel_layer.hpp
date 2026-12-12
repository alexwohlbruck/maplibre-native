#pragma once

#include <mln/gfx/depth_mode.hpp>
#include <mln/gfx/stencil_mode.hpp>
#include <mln/gfx/vertex_vector.hpp>
#include <mln/renderer/render_layer.hpp>
#include <mln/renderer/render_shading.hpp>
#include <mln/style/layers/tunnel_layer_impl.hpp>
#include <mln/tunnels/tunnel_build.hpp>

#include <string>

namespace mln {

namespace gfx {
class IndexVectorBase;
} // namespace gfx

namespace terrain {
class TerrainCarver;
} // namespace terrain

class SegmentBase;
class TunnelLayerTweaker;

/// Tunnels drawn in 3D, under the terrain and opening out of it (the web's `TunnelLayer`). The cuts of every cut tile
/// in view are built into portal meshes about an origin near the camera and carved into the terrain; the bore runs
/// under the ground, so it is drawn through its mouth alone, in one layer group that clears the stencil around it:
///
/// 1. the walls;
/// 2. each cut's lid and each mouth marked in the stencil (1 and 2) where nothing stands in front, colour off;
/// 3. the depth there reset to the far plane, and the floor set back into it, colour off;
/// 4. the walls again over the floor, inside the marks, and the bore inside the mouths;
/// 5. the floors over terrain too coarse to carve, under the same stencil test as the bore.
class RenderTunnelLayer final : public RenderLayer, public ShadingCaster {
public:
    explicit RenderTunnelLayer(Immutable<style::TunnelLayerImpl>);
    ~RenderTunnelLayer() override;

    void update(gfx::ShaderRegistry&,
                gfx::Context&,
                const TransformState&,
                const std::shared_ptr<UpdateParameters>&,
                const PaintParameters&,
                const RenderTree&,
                UniqueChangeRequestVec&) override;

    void layerChanged(const TransitionParameters&,
                      const Immutable<style::Layer::Impl>&,
                      UniqueChangeRequestVec&) override;
    void layerRemoved(UniqueChangeRequestVec&) override;
    /// Stop carving the terrain and draw nothing: for a layer out of its zoom range or hidden, which is not updated,
    /// so the ground goes back as it does when the web's layer builds nothing
    void release();

    // ShadingCaster: the walls standing out of the ground cast into the sun's map and take its shadow, as the web's do
    bool hasCasts() const override;
    void castKey(std::vector<double>&) const override;
    void drawCast(bool sun, RenderOrchestrator&, PaintParameters&, const shading::Mat4& toClip, double least) override;
    void uploadCasts(gfx::UploadPass&) override;
    void receive(gfx::Context&, const RenderShading&) override;

    /// One draw of the stencil sequence
    struct Step {
        const char* name;
        bool color;
        gfx::DepthMode depth;
        gfx::StencilMode stencil;
    };

private:
    void transition(const TransitionParameters&) override {}
    void evaluate(const PropertyEvaluationParameters&) override;
    bool hasTransition() const override { return false; }
    bool hasCrossfade() const override { return false; }
    bool is3D() const override { return true; }

    /// The cuts of every cut tile in view, each once, in the order the tiles and their features give them
    struct Served {
        std::vector<tunnels::ServedCut> cuts;
        std::vector<terrain::ServedBed> beds;
    };
    Served served(const TransformState&) const;

    struct MeshBuffers {
        std::shared_ptr<gfx::VertexVectorBase> vertices;
        std::shared_ptr<gfx::IndexVectorBase> indices;
        std::size_t count = 0;
    };
    MeshBuffers buffersOf(const tunnels::Mesh&) const;
    void buildDrawables(gfx::ShaderRegistry&, gfx::Context&);
    void buildCast(gfx::ShaderRegistry&, gfx::Context&);
    void buildExposedFloors(gfx::Context&, const std::vector<tunnels::FloorRange>&);
    void addDrawables(
        gfx::Context&, const MeshBuffers&, const std::vector<SegmentBase>&, const Step&, gfx::DrawPriority);

    gfx::ShaderProgramBasePtr shader;
    std::shared_ptr<TunnelLayerTweaker> tweaker;
    terrain::TerrainCarver* carver = nullptr;

    tunnels::Point origin{0, 0};
    std::string builtKey;
    double builtExaggeration = 0;
    bool stale = true;
    tunnels::BuiltTunnels built;
    MeshBuffers walls, mouth, lid, floor, bore;
    std::optional<std::string> exposedKey;

    /// The walls into the sun's depth (the web's `MeshShadow`), and a count bumped with every set of walls built
    gfx::ShaderProgramBasePtr castShader;
    LayerGroupBasePtr castGroup;
    uint64_t castVersion = 0;
};

} // namespace mln
