#include <mln/renderer/layers/render_mesh3d_layer.hpp>

#include <mln/actor/scheduler.hpp>
#include <mln/gfx/context.hpp>
#include <mln/gfx/cull_face_mode.hpp>
#include <mln/gfx/drawable_builder.hpp>
#include <mln/gfx/index_vector.hpp>
#include <mln/gfx/shader_registry.hpp>
#include <mln/gfx/texture2d.hpp>
#include <mln/gfx/vertex_attribute.hpp>
#include <mln/gfx/vertex_vector.hpp>
#include <mln/map/transform_state.hpp>
#include <mln/renderer/layer_group.hpp>
#include <mln/renderer/paint_parameters.hpp>
#include <mln/renderer/render_terrain.hpp>
#include <mln/renderer/sources/render_tiles3d_source.hpp>
#include <mln/renderer/update_parameters.hpp>
#include <mln/shaders/mesh3d_layer_ubo.hpp>
#include <mln/shaders/segment.hpp>
#include <mln/storage/file_source.hpp>
#include <mln/storage/resource.hpp>
#include <mln/storage/response.hpp>
#include <mln/tiles3d/content.hpp>
#include <mln/tiles3d/selection.hpp>
#include <mln/tiles3d/session.hpp>
#include <mln/util/async_request.hpp>
#include <mln/util/constants.hpp>
#include <mln/util/logging.hpp>
#include <mln/util/mat4.hpp>
#include <mln/util/projection.hpp>

#if MLN_RENDER_BACKEND_OPENGL
#include <mln/gl/texture2d.hpp>
#elif MLN_RENDER_BACKEND_METAL
#include <mln/mtl/context.hpp>
#include <mln/mtl/renderer_backend.hpp>
#include <mln/mtl/texture2d.hpp>
#include <Metal/Metal.hpp>
#endif

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <numbers>
#include <unordered_set>

namespace mln {

using namespace shaders;
using Tile3D = tiles3d::Tile;

namespace {

/// Requests open at once.
constexpr std::size_t maxRequests = 12;
/// Tiles put on the GPU in a frame, while the camera moves and while it rests.
constexpr std::size_t uploadsMoving = 2;
constexpr std::size_t uploadsResting = 6;
/// Frames a tile out of the selection keeps its GPU copy when under the budget, and a tileset its children.
constexpr uint64_t keepFrames = 600;
constexpr uint64_t keepTilesetFrames = 3600;
/// The web's ground measure: every 30 frames, rays 150 m apart, shifts over 150 m ignored (with terrain).
constexpr uint64_t groundEvery = 30;
constexpr double groundSpacing = 150;
constexpr double maxGroundOffset = 150;
/// Only tiles this fine measure the ground: coarse ones cut under the curved surface.
constexpr double groundTileError = 40;
constexpr gfx::DrawPriority clearBeforePriority = std::numeric_limits<gfx::DrawPriority>::min();
constexpr gfx::DrawPriority clearAfterPriority = std::numeric_limits<gfx::DrawPriority>::max();

double maxErrorFor(RenderQuality quality) {
    switch (quality) {
        case RenderQuality::High:
            return 16;
        case RenderQuality::Balanced:
            return 24;
        case RenderQuality::Battery:
            return 32;
    }
    return 16;
}

std::size_t budgetFor(RenderQuality quality) {
    return quality == RenderQuality::High ? std::size_t{256} << 20 : std::size_t{128} << 20;
}

bool transient(const Response::Error& error) {
    return error.reason == Response::Error::Reason::Server || error.reason == Response::Error::Reason::Connection;
}

/// Clip from anchor-local metres east, south and up (the landmarks' `anchorMatrix`): composed in double, then narrowed.
std::array<float, 16> anchorMatrix(const mat4& camera, double x, double y, double z, double perMetre) {
    std::array<float, 16> out{};
    for (int r = 0; r < 4; r++) {
        out[r] = static_cast<float>(camera[r] * perMetre);
        out[4 + r] = static_cast<float>(camera[4 + r] * perMetre);
        out[8 + r] = static_cast<float>(camera[8 + r] * perMetre);
        out[12 + r] = static_cast<float>(camera[r] * x + camera[4 + r] * y + camera[8 + r] * z + camera[12 + r]);
    }
    return out;
}

void visitTiles(Tile3D& tile, const std::function<void(Tile3D&)>& f) {
    f(tile);
    for (const auto& child : tile.children) visitTiles(*child, f);
}

std::shared_ptr<gfx::Texture2D> uploadTexture(gfx::Context& context, const PremultipliedImage& image) {
    auto texture = context.createTexture2D();
    texture->setSamplerConfiguration({.filter = gfx::TextureFilterType::Linear,
                                      .wrapU = gfx::TextureWrapType::Clamp,
                                      .wrapV = gfx::TextureWrapType::Clamp,
                                      .maxAnisotropy = 4,
                                      .mipmapped = true});
    texture->setFormat(gfx::TexturePixelType::RGBA, gfx::TextureChannelDataType::UnsignedByte);
    texture->upload(image.data.get(), image.size);
#if MLN_RENDER_BACKEND_OPENGL
    static_cast<gl::Texture2D&>(*texture).generateMipmaps();
#elif MLN_RENDER_BACKEND_METAL
    auto& mtlContext = static_cast<mtl::Context&>(context);
    if (auto* commandBuffer = mtlContext.getBackend().getCommandQueue()->commandBuffer()) {
        if (auto* blit = commandBuffer->blitCommandEncoder()) {
            blit->generateMipmaps(static_cast<mtl::Texture2D&>(*texture).getMetalTexture());
            blit->endEncoding();
        }
        commandBuffer->commit();
    }
#endif
    return texture;
}

} // namespace

RenderMesh3DLayer::RenderMesh3DLayer(Immutable<style::Mesh3DLayer::Impl> impl_)
    : RenderLayer(makeMutable<style::Mesh3DLayerProperties>(std::move(impl_))) {}

RenderMesh3DLayer::~RenderMesh3DLayer() = default;

void RenderMesh3DLayer::evaluate(const PropertyEvaluationParameters&) {
    auto properties = makeMutable<style::Mesh3DLayerProperties>(staticImmutableCast<style::Mesh3DLayer::Impl>(baseImpl));
    passes = RenderPass::Translucent;
    properties->renderPasses = mln::underlying_type(passes);
    evaluatedProperties = std::move(properties);
}

// Not the base's: a `3d-tiles` source has no render tiles for it to read
void RenderMesh3DLayer::prepare(const LayerPrepareParameters& parameters) {
    if (!parameters.source || parameters.source->baseImpl->type != style::SourceType::Tiles3D) return;
    const auto& source = static_cast<const RenderTiles3DSource&>(*parameters.source).impl();
    if (source.url != url) reset(source.url);
}

void RenderMesh3DLayer::reset(const std::string& url_) {
    removeAllDrawables();
    uploaded.clear();
    uploadedBytes = 0;
    inFlight.clear();
    parsed.clear();
    url = url_;
    stopped = false;
    sessionExpired = false;
    renewal.reset();
    renewedAt.reset();
    renewedRoot.reset();
    groundOffset = 0;
    groundMeasuredAt.reset();
    rules = std::make_unique<tiles3d::UrlRules>(url);
    root = rootTile(url);
}

std::shared_ptr<tiles3d::Tile> RenderMesh3DLayer::rootTile(const std::string& url) {
    // The root tileset as a tile of its own, so loading it is loading any external tileset
    auto root = std::make_shared<Tile3D>();
    root->content = Tile3D::Content::Tileset;
    root->url = url;
    root->geometricError = std::numeric_limits<double>::infinity();
    root->volume.halfAxes = {tiles3d::Vec3{1e8, 0, 0}, tiles3d::Vec3{0, 1e8, 0}, tiles3d::Vec3{0, 0, 1e8}};
    root->depth = -1;
    return root;
}

// The tiles stay on the GPU and their drawables are built again in the next update: Android's emulator removes every
// layer's drawables before each frame (RenderOrchestrator's Goldfish mitigation)
std::size_t RenderMesh3DLayer::removeAllDrawables() {
    for (auto& [tile, draw] : uploaded) {
        (void)tile;
        draw.drawables.clear();
    }
    clearBefore = nullptr;
    clearAfter = nullptr;
    return RenderLayer::removeAllDrawables();
}

void RenderMesh3DLayer::request(Tile3D& tile, FileSource& fileSource) {
    tile.state = Tile3D::State::Loading;
    Resource resource(Resource::Kind::Unknown, rules->sign(tile.url));
    // Google's terms allow keeping tiles only as their caching headers say, which the platform's HTTP cache honours
    resource.storagePolicy = Resource::StoragePolicy::Volatile;
    const std::weak_ptr<Tile3D> weak = tile.shared_from_this();
    const std::weak_ptr<int> layer = alive;
    auto sentSession = tiles3d::sessionParamOf(resource.url);
    inFlight[&tile] = fileSource.request(resource, [this, weak, layer, sentSession](const Response& response) {
        if (!layer.lock()) return;
        auto held = weak.lock();
        if (!held) return;
        if (response.error) {
            const auto now = Clock::now();
            const auto verdict = tiles3d::verdictFor({.status = tiles3d::statusOf(response),
                                                      .sentSession = sentSession,
                                                      .session = rules->session(),
                                                      .renewing = sessionExpired || renewal,
                                                      .renewedAt = renewedAt,
                                                      .now = now});
            if (verdict == tiles3d::SessionVerdict::Keep && renewedRoot && sentSession && sentSession == rules->session() &&
                tiles3d::statusOf(response) == 400) {
                rebuildFromRenewedRoot();
                if (invalidate) invalidate();
                return;
            }
            if (verdict == tiles3d::SessionVerdict::Refuse) {
                Log::Warning(Event::Render, "3D tiles stopped: " + response.error->message);
                stop();
            } else if (verdict == tiles3d::SessionVerdict::Renew || verdict == tiles3d::SessionVerdict::Retry) {
                // Asked again, once, with the fresh session: a second 400 within the interval is kept
                if (verdict == tiles3d::SessionVerdict::Renew) {
                    sessionExpired = true;
                    renewedAt = now;
                }
                held->state = Tile3D::State::Unloaded;
                inFlight.erase(held.get());
            } else if (!transient(*response.error)) {
                held->state = Tile3D::State::Failed;
                inFlight.erase(held.get());
            }
            // Transient failures stay open: the file source retries them with its backoff
            if (invalidate) invalidate();
            return;
        }
        if (response.notModified) return;
        // The fresh session works on the paths read before it
        if (sentSession && sentSession == rules->session()) renewedRoot.reset();
        const auto data = response.data;
        inFlight.erase(held.get());
        if (!data || response.noContent) {
            held->state = Tile3D::State::Failed;
        } else {
            received(held, data);
        }
        if (invalidate) invalidate();
    });
}

void RenderMesh3DLayer::received(const std::shared_ptr<Tile3D>& tile, const std::shared_ptr<const std::string>& data) {
    if (tile->content == Tile3D::Content::Tileset) {
        try {
            auto child = tiles3d::parseTileset(*data, tile->url, *rules, tile.get());
            child->parent = tile.get();
            tile->children = {std::move(child)};
            tile->externalChildren = true;
            tile->state = Tile3D::State::Ready;
        } catch (const std::exception& e) {
            Log::Warning(Event::Render, std::string("3D tileset: ") + e.what());
            tile->state = Tile3D::State::Failed;
        }
        return;
    }
    const std::weak_ptr<Tile3D> weak = tile;
    const std::weak_ptr<int> layer = alive;
    const auto anchor = tiles3d::toGeodetic(tile->volume.centre);
    Scheduler::GetBackground()->scheduleAndReplyValue(
        util::SimpleIdentity::Empty,
        [data, transform = tile->transform, anchor]() -> std::shared_ptr<const tiles3d::MeshContent> {
            try {
                return tiles3d::parseGlbContent(*data, transform, anchor);
            } catch (const std::exception& e) {
                Log::Warning(Event::Render, std::string("3D tile: ") + e.what());
                return nullptr;
            }
        },
        [this, weak, layer](const std::shared_ptr<const tiles3d::MeshContent>& content) {
            if (!layer.lock()) return;
            auto held = weak.lock();
            if (!held || held->state != Tile3D::State::Loading) return;
            if (!content) {
                held->state = Tile3D::State::Failed;
            } else {
                held->mesh = content;
                parsed.push_back(held);
            }
            if (invalidate) invalidate();
        });
}

void RenderMesh3DLayer::renew(FileSource& fileSource) {
    sessionExpired = false;
    Resource resource(Resource::Kind::Unknown, rules->root());
    resource.storagePolicy = Resource::StoragePolicy::Volatile;
    // The root's links name the session; a stored copy names the expired one
    resource.loadingMethod = Resource::LoadingMethod::NetworkOnly;
    const std::weak_ptr<int> layer = alive;
    renewal = fileSource.request(resource, [this, layer](const Response& response) {
        if (!layer.lock()) return;
        if (const auto status = tiles3d::statusOf(response); status && tiles3d::isRefusal(*status)) {
            Log::Warning(Event::Render, "3D tiles stopped: " + response.error->message);
            stop();
        } else if (!response.error && response.data) {
            if (auto session = tiles3d::sessionOf(*response.data)) {
                rules->renew(std::move(*session));
                renewedRoot = response.data;
            }
        }
        renewal.reset();
        if (invalidate) invalidate();
    });
}

void RenderMesh3DLayer::rebuildFromRenewedRoot() {
    const auto json = std::move(renewedRoot);
    removeAllDrawables();
    uploaded.clear();
    uploadedBytes = 0;
    inFlight.clear();
    parsed.clear();
    root = rootTile(url);
    root->state = Tile3D::State::Loading;
    received(root, json);
}

void RenderMesh3DLayer::stop() {
    stopped = true;
    inFlight.clear();
    parsed.clear();
    if (root) {
        visitTiles(*root, [](Tile3D& t) {
            if (t.state == Tile3D::State::Loading) t.state = Tile3D::State::Unloaded;
        });
    }
}

void RenderMesh3DLayer::ensureQuads(gfx::Context& context) {
    if (clearBefore || !layerGroup) return;
    auto vertices = std::make_shared<gfx::VertexVector<tiles3d::MeshVertex>>();
    for (const auto& corner : {std::array<float, 2>{-1, -1}, {1, -1}, {-1, 1}, {1, 1}}) {
        vertices->emplace_back(tiles3d::MeshVertex{{corner[0], corner[1], 0}, {0, 0}});
    }
    auto indices = std::make_shared<gfx::IndexVectorBase>(std::vector<uint16_t>{0, 1, 2, 1, 3, 2});
    const auto make = [&](gfx::DrawPriority priority) -> gfx::Drawable* {
        auto builder = context.createDrawableBuilder(getID() + "/clear");
        if (!builder) return nullptr;
        auto attributes = context.createVertexAttributeArray();
        if (const auto& attr = attributes->set(idMesh3DPositionVertexAttribute)) {
            attr->setSharedRawData(vertices, offsetof(tiles3d::MeshVertex, position), 0, sizeof(tiles3d::MeshVertex), gfx::AttributeDataType::Float3);
        }
        if (const auto& attr = attributes->set(idMesh3DUVVertexAttribute)) {
            attr->setSharedRawData(vertices, offsetof(tiles3d::MeshVertex, uv), 0, sizeof(tiles3d::MeshVertex), gfx::AttributeDataType::Float2);
        }
        builder->setShader(shader);
        builder->setIs3D(true);
        builder->setRenderPass(RenderPass::Translucent);
        builder->setEnableColor(false);
        builder->setColorMode(gfx::ColorMode::unblended());
        builder->setCullFaceMode(gfx::CullFaceMode::disabled());
        builder->setEnableStencil(false);
        builder->setEnableDepth(true);
        builder->setDepthType(gfx::DepthMaskType::ReadWrite);
        builder->setVertexAttributes(std::move(attributes));
        builder->setRawVertices({}, vertices->elements(), gfx::AttributeDataType::Float3);
        const SegmentBase segment{0, 0, vertices->elements(), indices->elements()};
        builder->setSegments(gfx::Triangles(), indices, &segment, 1);
        builder->setTexture(white, idMesh3DImageTexture);
        builder->flush(context);
        auto drawables = builder->clearDrawables();
        if (drawables.empty()) return nullptr;
        auto& drawable = drawables.front();
        drawable->setDrawPriority(priority);
        drawable->setEnableColor(false);
        // Far plane everywhere: the depth a clear leaves
        drawable->setDepthModeOverride(
            gfx::DepthMode{.func = gfx::DepthFunctionType::Always, .mask = gfx::DepthMaskType::ReadWrite, .range = {1, 1}});
        const Mesh3DDrawableUBO ubo{.matrix = {}, .color = {1, 1, 1, 1}, .params = {1, 0, 0, 0}};
        drawable->mutableUniformBuffers().createOrUpdate(idMesh3DDrawableUBO, &ubo, context);
        drawable->setEnabled(false);
        gfx::Drawable* raw = drawable.get();
        static_cast<LayerGroup&>(*layerGroup).addDrawable(std::move(drawable));
        return raw;
    };
    clearBefore = make(clearBeforePriority);
    clearAfter = make(clearAfterPriority);
}

void RenderMesh3DLayer::uploadTile(Tile3D& tile, gfx::Context& context) {
    const auto& content = *tile.mesh;
    TileDraw draw;
    for (const auto& image : content.images) draw.textures.push_back(uploadTexture(context, *image));
    for (const auto& part : content.parts) {
        if (part.indices.empty()) continue;
        auto vertices = std::make_shared<gfx::VertexVector<tiles3d::MeshVertex>>();
        vertices->reserve(part.vertices.size());
        for (const auto& v : part.vertices) vertices->emplace_back(v);
        draw.parts.push_back({.vertices = std::move(vertices),
                              .indices = std::make_shared<gfx::IndexVectorBase>(std::vector<uint16_t>(part.indices)),
                              .vertexCount = part.vertices.size(),
                              .indexCount = part.indices.size(),
                              .image = part.image,
                              .color = part.color});
    }
    buildDrawables(tile, draw, context);
    draw.bytes = content.bytes;
    uploadedBytes += draw.bytes;
    // Keep what the ground and credits read; the vertices and images live on the GPU now
    auto kept = std::make_shared<tiles3d::MeshContent>();
    kept->x = content.x;
    kept->y = content.y;
    kept->perMetre = content.perMetre;
    kept->credits = content.credits;
    kept->ground = content.ground;
    tile.mesh = std::move(kept);
    tile.state = Tile3D::State::Ready;
    uploaded.emplace(&tile, std::move(draw));
}

void RenderMesh3DLayer::buildDrawables(const Tile3D& tile, TileDraw& draw, gfx::Context& context) {
    for (const auto& part : draw.parts) {
        auto attributes = context.createVertexAttributeArray();
        if (const auto& attr = attributes->set(idMesh3DPositionVertexAttribute)) {
            attr->setSharedRawData(part.vertices,
                                   offsetof(tiles3d::MeshVertex, position),
                                   0,
                                   sizeof(tiles3d::MeshVertex),
                                   gfx::AttributeDataType::Float3);
        }
        if (const auto& attr = attributes->set(idMesh3DUVVertexAttribute)) {
            attr->setSharedRawData(part.vertices,
                                   offsetof(tiles3d::MeshVertex, uv),
                                   0,
                                   sizeof(tiles3d::MeshVertex),
                                   gfx::AttributeDataType::Float2);
        }
        auto builder = context.createDrawableBuilder(getID());
        if (!builder) return;
        builder->setShader(shader);
        builder->setIs3D(true);
        builder->setRenderPass(RenderPass::Translucent);
        builder->setEnableColor(true);
        builder->setColorMode(gfx::ColorMode::unblended());
        // The anchor's frame mirrors the tile's (south, not north), as the landmarks' does, so fronts stay anticlockwise
        builder->setCullFaceMode(gfx::CullFaceMode{.enabled = true,
                                                   .side = gfx::CullFaceSideType::Back,
                                                   .winding = gfx::CullFaceWindingType::CounterClockwise});
        builder->setEnableStencil(false);
        builder->setEnableDepth(true);
        builder->setDepthType(gfx::DepthMaskType::ReadWrite);
        builder->setVertexAttributes(std::move(attributes));
        builder->setRawVertices({}, part.vertexCount, gfx::AttributeDataType::Float3);
        const SegmentBase segment{0, 0, part.vertexCount, part.indexCount};
        builder->setSegments(gfx::Triangles(), part.indices, &segment, 1);
        builder->setTexture(part.image >= 0 ? draw.textures[part.image] : white, idMesh3DImageTexture);
        builder->flush(context);
        for (auto& drawable : builder->clearDrawables()) {
            drawable->setDrawPriority(tile.depth);
            drawable->setDepthModeOverride(gfx::DepthMode{
                .func = gfx::DepthFunctionType::LessEqual, .mask = gfx::DepthMaskType::ReadWrite, .range = {0, 1}});
            drawable->setEnabled(false);
            draw.drawables.push_back(drawable.get());
            static_cast<LayerGroup&>(*layerGroup).addDrawable(std::move(drawable));
            ++stats.drawablesAdded;
        }
    }
}

void RenderMesh3DLayer::unload(Tile3D& tile) {
    const auto found = uploaded.find(&tile);
    if (found != uploaded.end()) {
        const std::unordered_set<gfx::Drawable*> gone(found->second.drawables.begin(), found->second.drawables.end());
        if (layerGroup) {
            static_cast<LayerGroup&>(*layerGroup).removeDrawablesIf(
                [&](gfx::Drawable& drawable) { return gone.contains(&drawable); });
        }
        uploadedBytes -= found->second.bytes;
        uploaded.erase(found);
    }
    inFlight.erase(&tile);
    tile.mesh.reset();
    if (tile.state != Tile3D::State::Failed) tile.state = Tile3D::State::Unloaded;
}

void RenderMesh3DLayer::prune(Tile3D& tile) {
    for (const auto& child : tile.children) {
        if (tile.externalChildren && child->lastUsed + keepTilesetFrames < frame) {
            visitTiles(*child, [&](Tile3D& t) { unload(t); });
        } else {
            prune(*child);
        }
    }
    if (tile.externalChildren && std::ranges::all_of(tile.children, [&](const auto& c) {
            return c->lastUsed + keepTilesetFrames < frame;
        })) {
        tile.children.clear();
        tile.externalChildren = false;
        tile.state = Tile3D::State::Unloaded;
    }
}

void RenderMesh3DLayer::evict(std::size_t budget) {
    std::vector<Tile3D*> idle;
    for (const auto& [tile, draw] : uploaded) {
        (void)draw;
        if (tile->lastUsed != frame) idle.push_back(const_cast<Tile3D*>(tile));
    }
    std::ranges::sort(idle, [](const Tile3D* a, const Tile3D* b) { return a->lastUsed < b->lastUsed; });
    for (Tile3D* tile : idle) {
        if (uploadedBytes <= budget && tile->lastUsed + keepFrames >= frame) break;
        unload(*tile);
    }
}

double RenderMesh3DLayer::mapGround(const TransformState& state, const PaintParameters& paint) {
    return paint.terrain ? paint.terrain->getElevationForLatLng(state.getLatLng()).value_or(0) : 0;
}

void RenderMesh3DLayer::measureGround(const std::vector<Tile3D*>& drawn,
                                      const TransformState& state,
                                      const PaintParameters& paint) {
    if (groundMeasuredAt && frame < *groundMeasuredAt + groundEvery) return;
    const auto centre = state.getLatLng();
    const auto [cx, cy] = tiles3d::mercator(centre.longitude(), centre.latitude());
    const double step = groundSpacing * tiles3d::perMetreAt(centre.latitude());
    double lowest = std::numeric_limits<double>::infinity();
    for (int i = -1; i <= 1; i++) {
        for (int j = -1; j <= 1; j++) {
            const double x = cx + i * step, y = cy + j * step;
            const Tile3D* finest = nullptr;
            std::optional<double> height;
            for (const Tile3D* tile : drawn) {
                if (!tile->mesh || tile->geometricError > groundTileError) continue;
                if (finest && finest->depth >= tile->depth) continue;
                if (const auto h = tile->mesh->ground.at(x, y)) {
                    finest = tile;
                    height = h;
                }
            }
            if (height) lowest = std::min(lowest, *height);
        }
    }
    if (!std::isfinite(lowest)) return;
    groundMeasuredAt = frame;
    const double offset = mapGround(state, paint) - lowest;
    // With terrain the geoid is all that separates the two; without it the mesh's streets go to sea level
    if (!paint.terrain || std::abs(offset) <= maxGroundOffset) groundOffset = offset;
}

void RenderMesh3DLayer::updateCredits(const std::vector<Tile3D*>& drawn) {
    std::map<std::string, std::size_t> counts;
    for (const Tile3D* tile : drawn) {
        for (const auto& credit : tile->mesh->credits) counts[credit]++;
    }
    std::vector<std::pair<std::string, std::size_t>> ranked(counts.begin(), counts.end());
    std::ranges::stable_sort(ranked, [](const auto& a, const auto& b) { return a.second > b.second; });
    std::vector<std::string> next;
    next.reserve(ranked.size());
    for (auto& [credit, count] : ranked) {
        (void)count;
        next.push_back(std::move(credit));
    }
    credits = std::move(next);
}

void RenderMesh3DLayer::update(gfx::ShaderRegistry& shaders,
                               gfx::Context& context,
                               const TransformState& state,
                               const std::shared_ptr<UpdateParameters>& parameters,
                               const PaintParameters& paint,
                               const RenderTree&,
                               UniqueChangeRequestVec& changes) {
    if (!root || !parameters) return;
    if (!shader) shader = context.getGenericShader(shaders, "Mesh3DShader", gfx::ProjectionVariant::Mercator);
    if (!shader) return;
    if (!layerGroup) {
        auto group = context.createLayerGroup(layerIndex, /*initialCapacity=*/256, getID(), /*renderToTerrain=*/false);
        if (!group) return;
        setLayerGroup(std::move(group), changes);
    }
    if (!white) {
        white = context.createTexture2D();
        const std::array<uint8_t, 4> pixel{255, 255, 255, 255};
        white->setFormat(gfx::TexturePixelType::RGBA, gfx::TextureChannelDataType::UnsignedByte);
        white->upload(pixel.data(), Size{1, 1});
    }
    ensureQuads(context);
    auto& group = static_cast<LayerGroup&>(*layerGroup);
    const auto& size = state.getSize();
    // The mesh stands on the Mercator ground; the globe hands over to it well below z12
    if (state.isGlobeRendering() || size.isEmpty()) {
        group.visitDrawables([](gfx::Drawable& d) { d.setEnabled(false); });
        credits.clear();
        return;
    }
    frame++;

    const double worldSize = Projection::worldSize(state.getScale());
    const auto centre = state.getLatLng();
    const double metresPerUnit = util::M2PI * util::EARTH_RADIUS_M * std::cos(centre.latitude() * std::numbers::pi / 180);
    const auto* terrain = paint.terrain;
    mat4 camera;
    // The extrusions' projection, so the mesh's depth means what theirs does
    const auto& projection = terrain ? paint.transformParams.projMatrix : paint.transformParams.nearClippedProjMatrix;
    matrix::scale(camera, projection, worldSize, worldSize, metresPerUnit);
#if !MLN_RENDER_BACKEND_OPENGL
    if (terrain) matrix::remapClipZToUnitRange(camera);
#endif

    tiles3d::View view;
    std::copy(camera.begin(), camera.end(), view.clip.begin());
    view.sseFactor = size.height / (2 * std::tan(state.getFieldOfView() / 2));
    view.maxError = maxErrorFor(parameters->renderQuality);
    view.groundOffset = groundOffset;
    view.groundMeasured = groundMeasuredAt.has_value();
    view.groundHeight = mapGround(state, paint);
    view.frame = frame;
    if (const auto position = state.getFreeCameraOptions().position) {
        const auto [lng, lat] = tiles3d::lngLatOfMercator((*position)[0], (*position)[1]);
        view.eye = tiles3d::toEcef({lng, lat, (*position)[2] / tiles3d::perMetreAt(lat)});
    }
    auto selection = tiles3d::select(*root, view);

    if (!stopped && sessionExpired && !renewal && parameters->fileSource) renew(*parameters->fileSource);
    if (!stopped && !sessionExpired && !renewal && parameters->fileSource) {
        for (const auto& wanted : selection.requests) {
            if (inFlight.size() >= maxRequests) break;
            request(*wanted.tile, *parameters->fileSource);
        }
    }

    const std::size_t uploads = state.isChanging() ? uploadsMoving : uploadsResting;
    std::size_t done = 0;
    while (!parsed.empty() && done < uploads) {
        auto tile = parsed.front().lock();
        parsed.erase(parsed.begin());
        if (!tile || !tile->mesh || tile->state != Tile3D::State::Loading) continue;
        uploadTile(*tile, context);
        done++;
    }

    std::unordered_set<const Tile3D*> drawn(selection.draw.begin(), selection.draw.end());
    for (auto& [tile, draw] : uploaded) {
        if (draw.drawables.empty()) buildDrawables(*tile, draw, context);
        const bool on = drawn.contains(tile);
        for (auto* drawable : draw.drawables) drawable->setEnabled(on);
    }
    if (clearBefore) clearBefore->setEnabled(!selection.draw.empty());
    if (clearAfter) clearAfter->setEnabled(!selection.draw.empty());

    measureGround(selection.draw, state, paint);
    for (const Tile3D* tile : selection.draw) {
        const auto& content = *tile->mesh;
        const auto matrix = anchorMatrix(camera, content.x, content.y, groundOffset * content.perMetre, content.perMetre);
        const auto& draw = uploaded.at(tile);
        for (std::size_t i = 0; i < draw.drawables.size(); i++) {
            const Mesh3DDrawableUBO ubo{.matrix = matrix, .color = draw.parts[i].color, .params = {0, 0, 0, 0}};
            draw.drawables[i]->mutableUniformBuffers().createOrUpdate(idMesh3DDrawableUBO, &ubo, context);
        }
    }
    updateCredits(selection.draw);

    evict(budgetFor(parameters->renderQuality));
    prune(*root);
    if (!parsed.empty() && invalidate) invalidate();
}

} // namespace mln
