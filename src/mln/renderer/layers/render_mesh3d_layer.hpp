#pragma once

#include <mln/util/chrono.hpp>

#include <mln/renderer/render_layer.hpp>
#include <mln/style/layers/mesh3d_layer_impl.hpp>
#include <mln/tiles3d/tileset.hpp>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace mln {

class AsyncRequest;
class FileSource;

namespace gfx {
class Drawable;
class IndexVectorBase;
class Texture2D;
class VertexVectorBase;
} // namespace gfx

/// Draws a `3d-tiles` source: loads its tilesets and glTF content through the map's FileSource, chooses tiles by
/// screen-space error from the map's camera and draws them over what comes before, under what comes after.
class RenderMesh3DLayer final : public RenderLayer {
public:
    explicit RenderMesh3DLayer(Immutable<style::Mesh3DLayer::Impl>);
    ~RenderMesh3DLayer() override;

    void prepare(const LayerPrepareParameters&) override;
    void update(gfx::ShaderRegistry&,
                gfx::Context&,
                const TransformState&,
                const std::shared_ptr<UpdateParameters>&,
                const PaintParameters&,
                const RenderTree&,
                UniqueChangeRequestVec&) override;
    std::size_t removeAllDrawables() override;

    void setInvalidate(std::function<void()> fn) { invalidate = std::move(fn); }
    /// The data credits of the tiles drawn, the most common first (Google's attribution rule).
    const std::vector<std::string>& getCredits() const { return credits; }

private:
    void transition(const TransitionParameters&) override {}
    void evaluate(const PropertyEvaluationParameters&) override;
    bool hasTransition() const override { return false; }
    bool hasCrossfade() const override { return false; }
    bool is3D() const override { return true; }

    /// A primitive part as it is on the GPU, kept so its drawable can be built again from it
    struct Part {
        std::shared_ptr<gfx::VertexVectorBase> vertices;
        std::shared_ptr<gfx::IndexVectorBase> indices;
        std::size_t vertexCount = 0;
        std::size_t indexCount = 0;
        int image = -1;
        std::array<float, 4> color;
    };
    struct TileDraw {
        std::vector<Part> parts;
        std::vector<gfx::Drawable*> drawables;
        std::vector<std::shared_ptr<gfx::Texture2D>> textures;
        std::size_t bytes = 0;
    };

    void reset(const std::string& url);
    static std::shared_ptr<tiles3d::Tile> rootTile(const std::string& url);
    void request(tiles3d::Tile&, FileSource&);
    void received(const std::shared_ptr<tiles3d::Tile>&, const std::shared_ptr<const std::string>& data);
    void stop();
    /// Asks the root again, without the expired session, for a fresh one (the web app's `ProxyAuthPlugin.renew`)
    void renew(FileSource&);
    /// The tile tree read again from the renewed root, when the paths the old one named refuse the fresh session
    void rebuildFromRenewedRoot();
    void uploadTile(tiles3d::Tile&, gfx::Context&);
    void buildDrawables(const tiles3d::Tile&, TileDraw&, gfx::Context&);
    void unload(tiles3d::Tile&);
    void prune(tiles3d::Tile&);
    void evict(std::size_t budget);
    /// The map's ground at the centre: the terrain's height there, or sea level
    static double mapGround(const TransformState&, const PaintParameters&);
    void measureGround(const std::vector<tiles3d::Tile*>& drawn, const TransformState&, const PaintParameters&);
    void ensureQuads(gfx::Context&);
    void updateCredits(const std::vector<tiles3d::Tile*>& drawn);

    std::string url;
    std::unique_ptr<tiles3d::UrlRules> rules;
    std::shared_ptr<tiles3d::Tile> root;
    std::unordered_map<const tiles3d::Tile*, std::unique_ptr<AsyncRequest>> inFlight;
    std::vector<std::weak_ptr<tiles3d::Tile>> parsed;
    std::unordered_map<const tiles3d::Tile*, TileDraw> uploaded;
    std::size_t uploadedBytes = 0;
    bool stopped = false;
    /// Google called the session expired: no tile is asked for until the root has given a fresh one
    bool sessionExpired = false;
    std::unique_ptr<AsyncRequest> renewal;
    std::optional<TimePoint> renewedAt;
    /// The root the last renewal fetched, until a tile asked for with its session has answered
    std::shared_ptr<const std::string> renewedRoot;
    uint64_t frame = 0;
    double groundOffset = 0;
    /// The frame the ground was last measured in; empty until a drawn tile has given it
    std::optional<uint64_t> groundMeasuredAt;
    std::vector<std::string> credits;

    gfx::ShaderProgramBasePtr shader;
    std::shared_ptr<gfx::Texture2D> white;
    gfx::Drawable* clearBefore = nullptr;
    gfx::Drawable* clearAfter = nullptr;

    std::function<void()> invalidate;
    std::shared_ptr<int> alive = std::make_shared<int>(0);
};

} // namespace mln
