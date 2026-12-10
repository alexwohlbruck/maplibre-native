#include <mln/renderer/layers/render_landmark_layer.hpp>

#include <unordered_map>
#include <unordered_set>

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
#include <mln/objects/object_specs.hpp>
#include <mln/objects/vary.hpp>
#include <mln/renderer/buckets/fill_extrusion_bucket.hpp>
#include <mln/renderer/buckets/landmark_bucket.hpp>
#include <mln/renderer/layer_group.hpp>
#include <mln/renderer/light_pools.hpp>
#include <mln/renderer/paint_parameters.hpp>
#include <mln/renderer/render_terrain.hpp>
#include <mln/renderer/render_tile.hpp>
#include <mln/renderer/terrain_elevation_index.hpp>
#include <mln/renderer/update_parameters.hpp>
#include <mln/shaders/segment.hpp>
#include <mln/storage/file_source.hpp>
#include <mln/storage/resource.hpp>
#include <mln/storage/response.hpp>
#include <mln/style/sources/tile_source_impl.hpp>
#include <mln/terrain/ground_sampler.hpp>
#include <mln/terrain/terrain_carver.hpp>
#include <mln/util/async_request.hpp>
#include <mln/util/constants.hpp>
#include <mln/util/convert.hpp>
#include <mln/util/image.hpp>
#include <mln/util/logging.hpp>
#include <mln/util/mat4.hpp>
#include <mln/util/premultiply.hpp>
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
#include <numbers>

namespace mln {

using namespace shaders;
using namespace landmarks;

namespace {

constexpr double pi = std::numbers::pi;
constexpr double metresPerDegree = 111320;
constexpr double metresPerDegreeLat = 110574;
/// Zoom levels below its minzoom that a landmark on screen is kept for, and below its detail zoom the detail model.
constexpr double minzoomHysteresis = 0.3;
/// How long the buildings wait for the rest of the view's models before they are hidden.
constexpr Duration reportHold = std::chrono::milliseconds(1500);
/// How long a model no placement wants stays, and how many such are kept at most.
constexpr Duration evictAfter = std::chrono::seconds(600);
constexpr std::size_t maxIdleModels = 48;
constexpr Duration evictEvery = std::chrono::seconds(5);
/// Milliseconds a moving part's shadow holds a pose.
constexpr double castPoseMs = 66;
/// How long after a landmark leaves the web first looks whether its buildings are laid out again.
constexpr Duration lingerLook = std::chrono::milliseconds(150);
/// Glass draws after every opaque model, the farthest first; the glows after both.
constexpr gfx::DrawPriority glassPriority = 1'000'000;
/// Its name among the terrain carver's owners; ranked first, so a tunnel is cut into filled ground.
constexpr const char* carverOwner = "landmarks";
/// Fills of landmarks no longer drawn that are kept, so the ground under one that comes back is not raw for a frame
constexpr std::size_t rememberedFillCount = 64;

struct LandmarkVertex {
    std::array<float, 3> position;
    std::array<float, 3> normal;
    std::array<float, 2> uv;
    float material;
    float floodlight;
};
static_assert(sizeof(LandmarkVertex) == 10 * 4);

struct GlowInstance {
    std::array<float, 3> centre;
    std::array<float, 3> u;
    std::array<float, 3> v;
    std::array<float, 4> glow;
    std::array<float, 2> kind;
};
static_assert(sizeof(GlowInstance) == 15 * 4);

std::array<double, 2> mercator(double lng, double lat) {
    return {(180 + lng) / 360, (180 - (180 / pi) * std::log(std::tan(pi / 4 + (lat * pi) / 360))) / 360};
}

double perMetreAt(double latitude) {
    return 1 / (util::M2PI * util::EARTH_RADIUS_M * std::cos(latitude * pi / 180));
}

using Mat = std::array<double, 16>;

/// Clip from anchor-local metres (the web's `anchorMatrix`): composed in double, then narrowed.
std::array<float, 16> anchorMatrix(const Mat& camera, double x, double y, double z, double perMetre) {
    std::array<float, 16> out{};
    for (int r = 0; r < 4; r++) {
        out[r] = static_cast<float>(camera[r] * perMetre);
        out[4 + r] = static_cast<float>(camera[4 + r] * perMetre);
        out[8 + r] = static_cast<float>(camera[8 + r] * perMetre);
        out[12 + r] = static_cast<float>(camera[r] * x + camera[4 + r] * y + camera[8 + r] * z + camera[12 + r]);
    }
    return out;
}

/// Where the camera stands in a frame (the web's `eyeOf`).
std::array<float, 3> eyeOf(const std::array<float, 16>& m) {
    const auto row = [&](int r) {
        return std::array<double, 4>{m[r], m[4 + r], m[8 + r], m[12 + r]};
    };
    const auto a = row(0), b = row(1), c = row(3);
    const auto det3 = [](const std::array<double, 4>& p, const std::array<double, 4>& q, const std::array<double, 4>& t) {
        return p[0] * (q[1] * t[2] - q[2] * t[1]) - p[1] * (q[0] * t[2] - q[2] * t[0]) +
               p[2] * (q[0] * t[1] - q[1] * t[0]);
    };
    const double d = det3(a, b, c);
    if (std::abs(d) < 1e-12) return {0, 0, 1e6};
    std::array<float, 3> out{};
    for (int i = 0; i < 3; i++) {
        const auto col = [&](std::array<double, 4> v) {
            v[i] = -v[3];
            return v;
        };
        out[i] = static_cast<float>(det3(col(a), col(b), col(c)) / d);
    }
    return out;
}

/// Model to anchor metres (east, south, up), as three padded columns (the web's `localMatrix`).
std::array<float, 12> localMatrix(double bearing, double scale) {
    const double b = bearing * pi / 180;
    const auto c = static_cast<float>(std::cos(b) * scale);
    const auto s = static_cast<float>(std::sin(b) * scale);
    const auto k = static_cast<float>(scale);
    return {c, s, 0, 0, 0, 0, k, 0, -s, c, 0, 0};
}

constexpr std::array<float, 16> identity16{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

std::array<float, 3> srgb(const std::array<float, 4>& linear) {
    return {static_cast<float>(std::pow(linear[0], 1 / 2.2)),
            static_cast<float>(std::pow(linear[1], 1 / 2.2)),
            static_cast<float>(std::pow(linear[2], 1 / 2.2))};
}

} // namespace

/// A batch ready for the GPU: its vertices cut into runs a 16-bit index reaches.
struct RenderLandmarkLayer::Parsed {
    struct Chunk {
        std::vector<LandmarkVertex> vertices;
        std::vector<uint16_t> indices;
    };
    struct Batch {
        std::vector<std::pair<RGB, std::string>> materials;
        std::shared_ptr<UnassociatedImage> image;
        bool painted = false;
        float cutoff = -1;
        bool doubleSided = false;
        float opacity = 1;
        int node = -1;
        bool panes = false;
        std::vector<Chunk> chunks;
    };
    objects::GlbModel glb;
    Footprint footprint{};
    std::vector<Contact> contacts;
    std::optional<StandingSurface> surface;
    Coverage coverage;
    std::vector<float> halos;
    /// What its lamps and signs throw on the ground, and the glow round each bulb (`light_pools::poolFloats` each)
    std::vector<float> pools;
    std::vector<float> glows;
    Kind kind = Kind::Building;
    double height = 0;
    double reach = 0;
    std::vector<Batch> batches;
};

struct RenderLandmarkLayer::Model {
    std::unique_ptr<AsyncRequest> request;
    std::shared_ptr<const Parsed> parsed;
    bool failed = false;
    TimePoint used{};
    struct Part {
        std::shared_ptr<gfx::VertexVectorBase> vertices;
        std::shared_ptr<gfx::IndexVectorBase> indices;
        std::size_t vertexCount = 0;
        std::size_t indexCount = 0;
        std::size_t batch = 0;
    };
    std::vector<Part> parts;
    std::vector<gfx::Texture2DPtr> textures;
    std::shared_ptr<gfx::VertexVectorBase> halos;
    std::shared_ptr<gfx::VertexVectorBase> pools;
    std::shared_ptr<gfx::VertexVectorBase> glows;
    bool uploaded = false;
    std::map<int, std::array<float, 16>> pose;
    double poseAt = -1;
};

struct RenderLandmarkLayer::Placement {
    Landmark landmark;
    std::string key;
    double x = 0, y = 0, z = 0, perMetre = 0;
    double origin = 0;
    std::array<float, 52> ground{};
    ElevationGround elevated{};
    bool detailed = false;
    /// Cached footprint grid and bare heights so restanding on new drawn terrain reuses them without allocations.
    const Parsed* gridParsed = nullptr;
    bool hasGrid = false;
    std::vector<std::array<double, 2>> gridPoints;
    Point<double> sampleBoundsMin{0, 0};
    Point<double> sampleBoundsMax{0, 0};
    uint64_t standKey = 0;
    std::vector<double> bareRaw;
    uint64_t bareRawRevision = 0;
    uint64_t bareRawEpoch = 0;
    std::optional<ModelGround> cachedOwn;
    uint64_t ownGroundEpoch = 0;
};

namespace {

std::shared_ptr<const RenderLandmarkLayer::Parsed> parseModel(const std::string& bytes) {
    auto out = std::make_shared<RenderLandmarkLayer::Parsed>();
    out->glb = objects::parseGlb(bytes, true);
    const auto& glb = out->glb;
    out->footprint = {glb.min[0], glb.max[0], glb.min[2], glb.max[2]};
    out->contacts = groundContacts(glb.primitives, out->footprint);
    out->surface = standingSurface(glb.primitives);
    out->height = glb.max[1];
    out->reach = std::max({-static_cast<double>(glb.min[0]), static_cast<double>(glb.max[0]),
                           -static_cast<double>(glb.min[2]), static_cast<double>(glb.max[2]),
                           static_cast<double>(glb.max[1])});
    std::map<int, std::array<float, 16>> rest;
    if (glb.animation) rest = objects::poseGlb(*glb.animation, 0);
    out->coverage = planCoverage(glb, &rest);
    const auto halos = neonHalos(glb.primitives);
    out->halos = packHalos(halos);
    out->pools = landmarkPools(glb.primitives, halos);
    out->glows = landmarkGlows(glb.primitives);
    out->kind = std::ranges::any_of(glb.primitives, [](const auto& p) { return isWindow(p.material); }) ? Kind::Building
                                                                                                        : Kind::Other;
    for (const auto& batch : batchPrimitives(glb.primitives)) {
        RenderLandmarkLayer::Parsed::Batch b;
        const auto& first = *batch.primitives[0];
        for (const auto* p : batch.primitives) b.materials.emplace_back(srgb(p->color), p->material);
        const bool textured = !batch.uv.empty() && first.image;
        if (textured) {
            try {
                b.image = std::make_shared<UnassociatedImage>(util::unpremultiply(decodeImage(first.image->bytes)));
            } catch (...) {
                b.image.reset();
            }
        }
        b.painted = b.image && first.alphaMode != "MASK";
        b.cutoff = b.image && first.alphaMode == "MASK" ? first.alphaCutoff : -1;
        b.doubleSided = first.doubleSided;
        b.opacity = batch.opacity;
        b.node = first.node;
        b.panes = b.painted && isWindow(first.material);
        const std::size_t vertexCount = batch.position.size() / 3;
        const auto vertex = [&](uint32_t i) {
            return LandmarkVertex{
                .position = {batch.position[i * 3], batch.position[i * 3 + 1], batch.position[i * 3 + 2]},
                .normal = {batch.normal[i * 3], batch.normal[i * 3 + 1], batch.normal[i * 3 + 2]},
                .uv = b.image && batch.uv.size() >= (i + 1) * 2 ? std::array<float, 2>{batch.uv[i * 2], batch.uv[i * 2 + 1]}
                                                                : std::array<float, 2>{0, 0},
                .material = batch.material[i],
                .floodlight = batch.floodlight.empty() ? 0.0f : batch.floodlight[i]};
        };
        if (vertexCount <= 65535) {
            RenderLandmarkLayer::Parsed::Chunk chunk;
            chunk.vertices.reserve(vertexCount);
            for (uint32_t i = 0; i < vertexCount; i++) chunk.vertices.push_back(vertex(i));
            chunk.indices.reserve(batch.index.size());
            for (const auto i : batch.index) chunk.indices.push_back(static_cast<uint16_t>(i));
            b.chunks.push_back(std::move(chunk));
        } else {
            // Cut where the next triangle would take the run past a 16-bit index; the triangles keep their order.
            std::unordered_map<uint32_t, uint16_t> remap;
            RenderLandmarkLayer::Parsed::Chunk chunk;
            for (std::size_t t = 0; t + 2 < batch.index.size(); t += 3) {
                std::size_t added = 0;
                for (int k = 0; k < 3; k++) added += remap.contains(batch.index[t + k]) ? 0 : 1;
                if (chunk.vertices.size() + added > 65535) {
                    b.chunks.push_back(std::move(chunk));
                    chunk = {};
                    remap.clear();
                }
                for (int k = 0; k < 3; k++) {
                    const auto i = batch.index[t + k];
                    auto [it, fresh] = remap.try_emplace(i, static_cast<uint16_t>(chunk.vertices.size()));
                    if (fresh) chunk.vertices.push_back(vertex(i));
                    chunk.indices.push_back(it->second);
                }
            }
            if (!chunk.indices.empty()) b.chunks.push_back(std::move(chunk));
        }
        out->batches.push_back(std::move(b));
    }
    return out;
}

const style::LandmarkLayer::Impl& landmarkImpl(const Immutable<style::Layer::Impl>& impl) {
    return static_cast<const style::LandmarkLayer::Impl&>(*impl);
}

} // namespace

RenderLandmarkLayer::RenderLandmarkLayer(Immutable<style::LandmarkLayer::Impl> impl_)
    : RenderLayer(makeMutable<style::LandmarkLayerProperties>(std::move(impl_))),
      flavor(flavorOf(false)) {}

RenderLandmarkLayer::~RenderLandmarkLayer() = default;

const style::LandmarkLayer::Impl& RenderLandmarkLayer::impl() const {
    return landmarkImpl(baseImpl);
}

bool RenderLandmarkLayer::draws() const {
    return impl().role == LandmarkRole::Placements;
}

void RenderLandmarkLayer::evaluate(const PropertyEvaluationParameters&) {
    passes = draws() ? RenderPass::Translucent : RenderPass::None;
    auto properties = makeMutable<style::LandmarkLayerProperties>(
        staticImmutableCast<style::LandmarkLayer::Impl>(baseImpl));
    properties->renderPasses = mln::underlying_type(passes);
    evaluatedProperties = std::move(properties);
}

void RenderLandmarkLayer::layerChanged(const TransitionParameters& parameters,
                                       const Immutable<style::Layer::Impl>& newLayer,
                                       UniqueChangeRequestVec& changes_) {
    RenderLayer::layerChanged(parameters, newLayer, changes_);
    stale = true;
}

void RenderLandmarkLayer::layerRemoved(UniqueChangeRequestVec& changes_) {
    releaseCarver();
    if (ground && draws()) *ground = {};
    RenderLayer::layerRemoved(changes_);
}

std::size_t RenderLandmarkLayer::removeAllDrawables() {
    items.clear();
    builtKey.clear();
    castsChanged = true;
    for (auto& group : castGroups) {
        if (group) group->clearDrawables();
    }
    if (lightsGroup) lightsGroup->clearDrawables();
    return RenderLayer::removeAllDrawables();
}

std::vector<RenderLandmarkLayer::StateChange> RenderLandmarkLayer::takeStateChanges() {
    return std::exchange(changes, {});
}

std::vector<RenderLandmarkLayer::StateChange> RenderLandmarkLayer::releaseStates() {
    auto released = std::exchange(changes, {});
    for (const auto& [target, ids] : marked) {
        for (const auto& id : ids) released.push_back({target.first, target.second, id, false});
    }
    marked.clear();
    replaced.clear();
    return released;
}

bool RenderLandmarkLayer::isLoaded(bool updated) const {
    if (!draws()) return true;
    if (!changes.empty() || (updated && fillsPending)) return false;
    for (const auto& p : placements) {
        for (const auto* file : {&p.landmark.model, p.detailed ? &p.landmark.detail->model : nullptr}) {
            if (!file) continue;
            const auto it = models.find(*file);
            if (it == models.end() || (!it->second->failed && !it->second->parsed)) return false;
        }
    }
    return true;
}

std::map<std::string, std::string> RenderLandmarkLayer::drawnModels() const {
    std::map<std::string, std::string> out;
    for (const auto& p : placements) {
        const auto* model = drawnModel(p);
        if (!model) continue;
        const bool detail = p.detailed && models.contains(p.landmark.detail->model) &&
                            models.at(p.landmark.detail->model).get() == model;
        out[p.landmark.id] = detail ? p.landmark.detail->model : p.landmark.model;
    }
    return out;
}

void RenderLandmarkLayer::publishBuildings() {
    auto& scene = *impl().scene;
    const landmarks::SourceLayer key{impl().source, impl().sourceLayer};
    auto& tiles = scene.buildings[key];
    tiles.clear();
    std::string text;
    if (renderTiles) {
        std::set<CanonicalTileID> seen;
        for (const RenderTile& tile : *renderTiles) {
            const auto& id = tile.getOverscaledTileID().canonical;
            const auto* data = tile.getLayerRenderData(*baseImpl);
            if (!data || !data->bucket || !seen.insert(id).second) continue;
            const auto bucket = std::static_pointer_cast<const LandmarkBucket>(data->bucket);
            if (!bucket->data) continue;
            tiles.push_back({id, bucket->data});
            text += util::toString(id.z) + "/" + util::toString(id.x) + "/" + util::toString(id.y) + ":" +
                    std::to_string(reinterpret_cast<uintptr_t>(bucket->data.get())) + "|";
        }
    }
    scene.keys[key] = std::move(text);
}

bool RenderLandmarkLayer::ready(const std::string& file) const {
    const auto it = models.find(file);
    return it != models.end() && it->second->parsed;
}

const RenderLandmarkLayer::Model* RenderLandmarkLayer::drawnModel(const Placement& p) const {
    const auto low = models.find(p.landmark.model);
    if (low == models.end() || !low->second->uploaded) return nullptr;
    if (p.detailed) {
        const auto detail = models.find(p.landmark.detail->model);
        if (detail != models.end() && detail->second->uploaded) return detail->second.get();
    }
    return low->second.get();
}

void RenderLandmarkLayer::load(const std::string& file, TimePoint now, const std::shared_ptr<FileSource>& fileSource) {
    if (const auto it = models.find(file); it != models.end()) {
        it->second->used = now;
        return;
    }
    auto model = std::make_shared<Model>();
    model->used = now;
    models.emplace(file, model);
    const auto& options = *impl().options;
    std::string url = options.modelURL;
    if (const auto at = url.find("{file}"); at != std::string::npos) url.replace(at, 6, file);
    if (!fileSource || url.empty()) {
        model->failed = true;
        return;
    }
    const std::weak_ptr<Model> weak = model;
    const std::weak_ptr<int> layer = alive;
    auto wake = invalidate;
    // A model that will not load leaves its building standing. Not retried: the name is content-addressed.
    model->request = fileSource->request(Resource(Resource::Kind::Unknown, url), [this, layer, weak, wake, file](const Response& response) {
        auto held = weak.lock();
        if (!held) return;
        held->request.reset();
        if (response.error || !response.data || response.noContent) {
            held->failed = true;
            Log::Warning(Event::Render, "landmark model " + file + " did not load");
            if (layer.lock()) settle();
            if (wake) wake();
            return;
        }
        Scheduler::GetBackground()->scheduleAndReplyValue(
            util::SimpleIdentity::Empty,
            [data = response.data, file]() -> std::shared_ptr<const Parsed> {
                try {
                    return parseModel(*data);
                } catch (const std::exception& e) {
                    Log::Warning(Event::Render, "landmark model " + file + ": " + e.what());
                    return nullptr;
                }
            },
            [this, layer, weak, wake](const std::shared_ptr<const Parsed>& parsed) {
                if (auto model = weak.lock()) {
                    model->parsed = parsed;
                    model->failed = !parsed;
                }
                // What it replaces is known before the next frame, which a still image waits on, applies it.
                if (layer.lock()) settle();
                if (wake) wake();
            });
    });
}

bool RenderLandmarkLayer::stand(Placement& p, const PaintParameters& paint) {
    const auto& landmark = p.landmark;
    const auto it = models.find(landmark.model);
    const auto* parsed = it != models.end() ? it->second->parsed.get() : nullptr;
    const auto* terrain = paint.terrain;
    double base = 0;
    std::array<float, 52> nextGround{};
    uint64_t nextStandKey = 0;
    if (terrain) {
        constexpr double nan = std::numeric_limits<double>::quiet_NaN();
        const auto index = terrain->getElevationIndex();
        const auto sample = [&](const std::array<double, 2>& point) -> double {
            const LatLng at{point[1], point[0]};
            if (index) {
                if (const auto h = index->getElevation(at)) return *h;
            }
            if (const auto h = terrain->getElevationForLatLng(at)) return *h;
            return 0;
        };
        const double exaggeration = terrain->getExaggeration();
        const terrain::GroundFill* filling = nullptr;
        if (!fills.empty()) {
            const auto found = std::ranges::find(fills, p.key, &decltype(fills)::value_type::first);
            if (found != fills.end()) filling = &found->second;
        }
        if (!p.hasGrid || p.gridParsed != parsed) {
            p.gridPoints = parsed ? groundGrid(landmark, parsed->footprint)
                                  : std::vector<std::array<double, 2>>{{landmark.lng, landmark.lat}};
            p.gridParsed = parsed;
            p.hasGrid = true;
            p.bareRaw.clear();
            p.cachedOwn.reset();
            p.standKey = 0;
            double minX = std::numeric_limits<double>::infinity();
            double minY = std::numeric_limits<double>::infinity();
            double maxX = -std::numeric_limits<double>::infinity();
            double maxY = -std::numeric_limits<double>::infinity();
            const auto include = [&](const std::array<double, 2>& lngLat) {
                const auto w = Projection::project(LatLng{lngLat[1], lngLat[0]}, 0);
                minX = std::min(minX, w.x);
                minY = std::min(minY, w.y);
                maxX = std::max(maxX, w.x);
                maxY = std::max(maxY, w.y);
            };
            for (const auto& pt : p.gridPoints) include(pt);
            if (parsed) {
                for (const auto& [cx, cy, cz] : parsed->contacts) include(modelToLngLat(landmark, cx, cz));
            }
            p.sampleBoundsMin = {minX, minY};
            p.sampleBoundsMax = {maxX, maxY};
        }
        if (index && !p.gridPoints.empty()) {
            if (const uint64_t ek = index->elevationKeyForBox(p.sampleBoundsMin, p.sampleBoundsMax); ek != 0) {
                uint64_t h = ek;
                const auto mix = [&h](uint64_t v) {
                    h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
                };
                mix(reinterpret_cast<uintptr_t>(filling));
                mix(bareRevision);
                mix(bareEpoch);
                mix(reinterpret_cast<uintptr_t>(parsed));
                nextStandKey = h ? h : 1;
                if (nextStandKey == p.standKey) return false;
            }
        }
        const auto filled = [&](const std::array<double, 2>& point) -> std::optional<double> {
            if (!filling) return std::nullopt;
            const auto [x, y] = mercator(point[0], point[1]);
            return terrain::fillAt(*filling, {x, y});
        };
        // The ground as the terrain draws it, brought down to the fill where its tiles have not been filled yet; and
        // the ground before the fill, raw, where the fill reaches.
        const auto drawnAt = [&](const std::array<double, 2>& point) {
            const double h = sample(point);
            const auto f = h != 0 && filling ? filled(point) : std::nullopt;
            return f ? std::min(h, *f * exaggeration) : h;
        };
        const auto unfilled = [&](const std::array<double, 2>& point) {
            if (filling && filled(point)) return bareAt(point);
            const double h = sample(point) / exaggeration;
            return h != 0 && !std::isnan(h) ? h : nan;
        };
        const bool bareStale = p.bareRaw.size() != p.gridPoints.size() || p.bareRawRevision != bareRevision ||
                               p.bareRawEpoch != bareEpoch;
        if (bareStale) {
            p.bareRaw.resize(p.gridPoints.size());
            if (bare) {
                for (std::size_t i = 0; i < p.gridPoints.size(); i++) p.bareRaw[i] = bareAt(p.gridPoints[i]);
            } else {
                std::ranges::fill(p.bareRaw, nan);
            }
            p.bareRawRevision = bareRevision;
            p.bareRawEpoch = bareEpoch;
        }
        groundHeights.clear();
        groundHeights.reserve(p.gridPoints.size());
        for (const auto& point : p.gridPoints) groundHeights.push_back(drawnAt(point));
        groundUnder.clear();
        ModelGround own;
        if (parsed) {
            if (p.cachedOwn && p.ownGroundEpoch == bareEpoch) {
                own = *p.cachedOwn;
            } else if (const auto known = knownGround(landmark, *parsed)) {
                own = *known;
                p.cachedOwn = own;
                p.ownGroundEpoch = bareEpoch;
            } else {
                groundContacts.clear();
                groundContacts.reserve(parsed->contacts.size());
                for (const auto& [x, y, z] : parsed->contacts) {
                    groundContacts.push_back(unfilled(modelToLngLat(landmark, x, z)));
                }
                own = modelGround(parsed->contacts, groundContacts, landmark.scale);
            }
            groundUnder.reserve(parsed->contacts.size());
            for (const auto& [x, y, z] : parsed->contacts) {
                groundUnder.push_back(drawnAt(modelToLngLat(landmark, x, z)));
            }
        }
        const double sink = groundSink(own, true);
        const auto grounded = groundModel(groundHeights, exaggeration, own, landmark.scale, sink, p.bareRaw, groundUnder);
        base = grounded.lowest + grounded.offset * landmark.scale - sink;
        if (parsed) std::ranges::copy(grounded.ground, nextGround.begin());
    }
    const double nextOrigin = base + landmark.elevation;
    const double nextZ = nextOrigin * p.perMetre;
    const auto nextElevated = elevationGround(landmark.elevation, landmark.scale, terrain != nullptr);
    const bool changed = nextOrigin != p.origin || nextZ != p.z || nextGround != p.ground ||
                         nextElevated.groundAt != p.elevated.groundAt || nextElevated.floor != p.elevated.floor;
    p.origin = nextOrigin;
    p.z = nextZ;
    p.ground = nextGround;
    p.elevated = nextElevated;
    p.standKey = nextStandKey;
    return changed;
}

RenderLandmarkLayer::Placement RenderLandmarkLayer::place(const Landmark& landmark,
                                                          const PaintParameters& paint,
                                                          bool detailed) {
    Placement p;
    p.landmark = landmark;
    p.key = placementKey(landmark);
    p.detailed = detailed;
    const auto [x, y] = mercator(landmark.lng, landmark.lat);
    p.perMetre = perMetreAt(landmark.lat);
    p.x = x;
    p.y = y;
    stand(p, paint);
    return p;
}

void RenderLandmarkLayer::restand(const PaintParameters& paint, bool bareChanged) {
    if (paint.terrain && (bareChanged || fillsPending)) {
        const std::size_t before = fills.size();
        fillsPending = false;
        for (const auto& p : placements) fill(p.landmark);
        if (fills.size() != before) carveFills();
    }
    bool changed = false;
    for (auto& p : placements) changed |= stand(p, paint);
    for (auto& p : leaving) changed |= stand(p, paint);
    if (changed) {
        showLeaving();
        version++;
    }
}

double RenderLandmarkLayer::bareAt(const std::array<double, 2>& lngLat) {
    if (!bare) return std::numeric_limits<double>::quiet_NaN();
    const auto [x, y] = mercator(lngLat[0], lngLat[1]);
    return bare->at({x, y}).value_or(std::numeric_limits<double>::quiet_NaN());
}

void RenderLandmarkLayer::updateBare(const UpdateParameters& parameters, const PaintParameters& paint) {
    carver = paint.terrainCarver;
    const auto* terrain = paint.terrain;
    const Tileset* tileset = nullptr;
    if (terrain && carver) {
        for (const auto& source : *parameters.sources) {
            if (source->id != terrain->getSourceID() || source->type != style::SourceType::RasterDEM) continue;
            const auto& tiles = static_cast<const style::TileSource::Impl&>(*source).tileset;
            if (tiles && !tiles->tiles.empty()) tileset = &*tiles;
        }
    }
    if (!tileset) {
        if (bare || !fills.empty()) releaseCarver();
        return;
    }
    if (bare && bareTemplate == tileset->tiles.front()) return;
    releaseCarver();
    carver = paint.terrainCarver;
    bareTemplate = tileset->tiles.front();
    const auto zoom = static_cast<uint8_t>(std::min<int>(tileset->zoomRange.max, 15));
    bare = std::make_unique<terrain::GroundSampler>(
        terrain::fileSourceHeights(parameters.fileSource, *tileset),
        terrain::GroundSampler::Options{.zoom = zoom,
                                        .minZoom = static_cast<uint8_t>(std::max(0, zoom - 5)),
                                        .capacity = 24,
                                        .onLoad = [this] {
                                            bareRevision++;
                                            if (invalidate) invalidate();
                                        }});
}

std::optional<ModelGround> RenderLandmarkLayer::knownGround(const Landmark& landmark, const Parsed& parsed) {
    const auto key = landmark.id + " " + landmark.model + " " + util::toString(landmark.lng) + " " +
                     util::toString(landmark.lat) + " " + util::toString(landmark.bearing) + " " +
                     util::toString(landmark.scale);
    if (const auto it = grounds.find(key); it != grounds.end()) return it->second;
    // Kept only from the detailed DEM: the drawn terrain is coarse far from the eye, and read there it can make a
    // model built on the terrain look flat.
    std::vector<double> raw;
    for (const auto& [x, y, z] : parsed.contacts) {
        raw.push_back(bareAt(modelToLngLat(landmark, x, z)));
        if (!std::isfinite(raw.back())) return std::nullopt;
    }
    const auto fitted = modelGround(parsed.contacts, raw, landmark.scale);
    grounds.emplace(key, fitted);
    return fitted;
}

void RenderLandmarkLayer::fill(const Landmark& landmark) {
    const auto key = placementKey(landmark);
    if (!carver || !bare || landmark.elevation > 0 || fillsChecked.contains(key) ||
        std::ranges::find(fills, key, &decltype(fills)::value_type::first) != fills.end()) {
        return;
    }
    const auto it = models.find(landmark.model);
    const auto* parsed = it != models.end() ? it->second->parsed.get() : nullptr;
    if (!parsed || parsed->coverage.sums.empty() || parsed->coverage.sums.back() <= 0) return;
    for (const auto& [x, y, z] : parsed->contacts) {
        const auto at = modelToLngLat(landmark, x, z);
        const auto [mx, my] = mercator(at[0], at[1]);
        if (!bare->at({mx, my})) {
            fillsPending = true;
            return;
        }
    }
    // Not under one built on the DEM, whose feet stand on that ground; that waits until its ground is known.
    const auto known = knownGround(landmark, *parsed);
    if (!known) return;
    if (known->follows) {
        fillsChecked.insert(key);
        return;
    }
    const auto& c = parsed->coverage;
    const terrain::Coverage coverage{.minX = c.bounds.minX,
                                     .maxX = c.bounds.maxX,
                                     .minZ = c.bounds.minZ,
                                     .maxZ = c.bounds.maxZ,
                                     .cell = c.cell,
                                     .cols = c.cols,
                                     .rows = c.rows,
                                     .sums = c.sums};
    bool missing = false;
    auto made = terrain::groundFill(
        coverage,
        [&](double x, double z) {
            const auto at = modelToLngLat(landmark, x, z);
            const auto [mx, my] = mercator(at[0], at[1]);
            return terrain::Point{mx, my};
        },
        landmark.scale,
        [&](const terrain::Point& point) {
            const auto h = bare->at(point);
            if (!h) {
                missing = true;
                fillsPending = true;
            }
            return h;
        });
    if (made) {
        fills.emplace_back(key, std::move(*made));
    } else if (!missing) {
        fillsChecked.insert(key);
    }
}

void RenderLandmarkLayer::carveFills() {
    if (!carver) return;
    std::set<std::string> drawn;
    for (const auto& p : shown) drawn.insert(placementKey(p.landmark));
    decltype(fills) gone, kept;
    for (auto& entry : fills) (drawn.contains(entry.first) ? kept : gone).push_back(std::move(entry));
    if (gone.size() > rememberedFillCount) {
        gone.erase(gone.begin(), gone.begin() + static_cast<std::ptrdiff_t>(gone.size() - rememberedFillCount));
    }
    fills = std::move(gone);
    std::ranges::move(kept, std::back_inserter(fills));
    std::string key;
    for (const auto& [k, fill] : fills) key += k + "|";
    if (key == carvedKey) return;
    carvedKey = std::move(key);
    terrain::TerrainCarver::Carvings carvings;
    for (const auto& [k, fill] : fills) carvings.emplace_back(k, terrain::fillCarving(fill));
    carver->set(carverOwner, std::move(carvings), {});
}

void RenderLandmarkLayer::publishGround() {
    if (!ground) return;
    GroundSurfaces next;
    for (const auto& p : placements) {
        const auto* model = drawnModel(p);
        const auto low = models.find(p.landmark.model);
        std::shared_ptr<const Parsed> parsed = model && model->parsed && model->parsed->surface ? model->parsed : nullptr;
        if (!parsed && low != models.end() && low->second->parsed && low->second->parsed->surface) {
            parsed = low->second->parsed;
        }
        if (!parsed) continue;
        const bool detail = low == models.end() || model != low->second.get();
        next.key += p.landmark.id + (detail ? ":detail:" : ":low:") + util::toString(std::round(p.origin * 100) / 100) + "|";
        next.entries.push_back({.landmark = p.landmark,
                                .origin = p.origin,
                                .surface = std::shared_ptr<const StandingSurface>(parsed, &*parsed->surface)});
    }
    if (next.key == ground->key) return;
    *ground = std::move(next);
    if (invalidate) invalidate();
}

void RenderLandmarkLayer::releaseCarver() {
    if (carver) carver->clear(carverOwner);
    fills.clear();
    fillsChecked.clear();
    carvedKey.clear();
    grounds.clear();
    bare.reset();
    bareTemplate.clear();
    bareEpoch++;
}

void RenderLandmarkLayer::gather(const TransformState& state, const PaintParameters& paint, bool groundChanged) {
    const double zoom = state.getZoom();
    gatherZoom = zoom;
    gatherZoomLow = -std::numeric_limits<double>::infinity();
    gatherZoomHigh = std::numeric_limits<double>::infinity();
    gatherHasCarried = false;
    const auto noteThreshold = [&](double threshold) {
        if (zoom < threshold) {
            gatherZoomHigh = std::min(gatherZoomHigh, threshold);
        } else {
            gatherZoomLow = std::max(gatherZoomLow, threshold);
        }
    };

    mln::unordered_map<std::string_view, const Placement*> previous;
    previous.reserve(placements.size());
    for (const auto& p : placements) previous.emplace(p.landmark.id, &p);
    const auto minzoom = [&](const Landmark& l) {
        return l.minzoom - (previous.contains(l.id) ? minzoomHysteresis : 0);
    };
    const auto detailedThreshold = [&](const Landmark& l) -> std::optional<double> {
        if (!l.detail || quality == RenderQuality::Battery) return std::nullopt;
        const auto was = previous.find(l.id);
        const double later = quality == RenderQuality::Balanced ? 0.5 : 0;
        return l.detail->zoom + later - (was != previous.end() && was->second->detailed ? minzoomHysteresis : 0);
    };
    const auto detailed = [&](const Landmark& l) {
        const auto threshold = detailedThreshold(l);
        return threshold && zoom >= *threshold;
    };
    const auto& indoors = impl().options->indoorBuildings;
    const auto showsIndoors = [&](const Landmark& l) {
        return std::ranges::any_of(l.replaces, [&](const std::string& r) { return std::ranges::find(indoors, r) != indoors.end(); });
    };
    mln::unordered_set<std::string_view> seen;
    std::vector<Landmark> wanted;
    for (const auto& [id, bucket] : buckets) {
        for (const auto& l : bucket->placements) {
            if (seen.contains(l.id) || showsIndoors(l)) continue;
            const double mz = minzoom(l);
            noteThreshold(mz);
            if (zoom < mz) continue;
            if (const auto dz = detailedThreshold(l)) noteThreshold(*dz);
            seen.insert(l.id);
            wanted.push_back(l);
        }
    }
    // A landmark whose tile is between loads is still there.
    const auto bounds = [&] {
        const Size size = state.getSize();
        const double focal = state.getCameraToCenterDistance();
        const double horizon = std::tan(pi / 2 - state.getPitch()) * focal * 0.85;
        const double top = std::clamp(size.height / 2.0 - horizon, 0.0, static_cast<double>(size.height));
        std::array<double, 4> b{180, 90, -180, -90};
        for (const auto& [sx, sy] : std::array<std::array<double, 2>, 4>{
                 {{0, top}, {double(size.width), top}, {double(size.width), double(size.height)}, {0, double(size.height)}}}) {
            const auto at = state.screenCoordinateToLatLng({sx, sy});
            b = {std::min(b[0], at.longitude()), std::min(b[1], at.latitude()), std::max(b[2], at.longitude()),
                 std::max(b[3], at.latitude())};
        }
        return b;
    }();
    const double dx = (bounds[2] - bounds[0]) / 2, dy = (bounds[3] - bounds[1]) / 2;
    for (const auto& [id, p] : previous) {
        const auto& l = p->landmark;
        if (seen.contains(id) || showsIndoors(l)) continue;
        const double mz = minzoom(l);
        noteThreshold(mz);
        if (zoom < mz) continue;
        if (l.lng < bounds[0] - dx || l.lng > bounds[2] + dx || l.lat < bounds[1] - dy || l.lat > bounds[3] + dy) continue;
        if (const auto dz = detailedThreshold(l)) noteThreshold(*dz);
        gatherHasCarried = true;
        seen.insert(id);
        wanted.push_back(l);
    }
    // Filled before any is placed: the ground each stands on comes down to its fill.
    fillsPending = false;
    if (paint.terrain) {
        for (const auto& l : wanted) fill(l);
    }
    std::vector<Placement> next;
    next.reserve(wanted.size());
    for (const auto& l : wanted) {
        const bool wantDetailed = detailed(l);
        const auto was = previous.find(l.id);
        if (was != previous.end() && was->second->key == placementKey(l) && was->second->detailed == wantDetailed) {
            const auto it = models.find(l.model);
            const Parsed* parsed = it != models.end() ? it->second->parsed.get() : nullptr;
            Placement reused = *was->second;
            if (groundChanged || reused.gridParsed != parsed) {
                stand(reused, paint);
            }
            next.push_back(std::move(reused));
        } else {
            next.push_back(place(l, paint, wantDetailed));
        }
    }
    // Landmarks that left keep being drawn a moment, so the swap back to their buildings has no gap (the web's `leave`)
    std::vector<Placement> gone;
    for (const auto& [id, p] : previous) {
        if (!seen.contains(id) && ready(p->landmark.model)) gone.push_back(*p);
    }
    std::erase_if(leaving, [&](const Placement& p) {
        return seen.contains(p.landmark.id) ||
               std::ranges::any_of(gone, [&](const Placement& g) { return g.landmark.id == p.landmark.id; });
    });
    std::ranges::move(gone, std::back_inserter(leaving));
    if (!gone.empty()) leftAt = Clock::now();

    const auto sameShown = [](const std::vector<Placement>& a, const std::vector<Placement>& b) {
        if (a.size() != b.size()) return false;
        for (std::size_t i = 0; i < a.size(); ++i) {
            if (a[i].key != b[i].key || a[i].detailed != b[i].detailed || a[i].origin != b[i].origin ||
                a[i].z != b[i].z || a[i].ground != b[i].ground ||
                a[i].elevated.groundAt != b[i].elevated.groundAt || a[i].elevated.floor != b[i].elevated.floor) {
                return false;
            }
        }
        return true;
    };
    std::vector<Placement> prevShown = std::move(shown);
    placements = std::move(next);
    showLeaving();
    carveFills();
    if (stale || !sameShown(prevShown, shown)) {
        version++;
    }
    std::string identity;
    for (const auto& p : placements) identity += placementKey(p.landmark) + "|";
    if (identity != placementsIdentity) {
        placementsIdentity = std::move(identity);
        placementsVersion++;
    }
}

void RenderLandmarkLayer::showLeaving() {
    shown = placements;
    shown.insert(shown.end(), leaving.begin(), leaving.end());
}

void RenderLandmarkLayer::linger(TimePoint now) {
    if (leaving.empty()) return;
    // The web lets them go once the building sources have laid out again, looked at first 150 ms on and at most
    // 1.5 s on. Here the buildings come back by feature state in the next frame, so they are laid out at the first look.
    if (now - leftAt >= lingerLook) {
        leaving.clear();
        showLeaving();
        carveFills();
        version++;
    } else if (invalidate) {
        invalidate();
    }
}

void RenderLandmarkLayer::findContained() {
    struct Reach {
        const Placement* p;
        const Coverage* coverage;
        double reach;
        double k;
        std::string id;
    };
    std::vector<Reach> reaches;
    for (const auto& p : placements) {
        const auto it = models.find(p.landmark.model);
        if (it == models.end() || !it->second->parsed) continue;
        const auto& b = it->second->parsed->coverage.bounds;
        reaches.push_back({&p, &it->second->parsed->coverage,
                           std::max({-b.minX, b.maxX, -b.minZ, b.maxZ}) * p.landmark.scale * 1.5,
                           std::cos(p.landmark.lat * pi / 180) * metresPerDegree, placementKey(p.landmark)});
    }
    if (reaches.empty()) {
        hiddenFor.clear();
        containedRefs.clear();
        containedIds.clear();
        return;
    }
    mln::unordered_map<std::string_view, std::size_t> rank;
    rank.reserve(reaches.size());
    for (std::size_t i = 0; i < reaches.size(); i++) rank.emplace(reaches[i].id, i);
    auto previous = std::exchange(tileJudgements, {});
    const auto& scene = *impl().scene;
    for (std::size_t sourceLayerIdx = 0; sourceLayerIdx < impl().buildings.size(); ++sourceLayerIdx) {
        const auto& sourceLayer = impl().buildings[sourceLayerIdx];
        const auto found = scene.buildings.find(sourceLayer);
        if (found == scene.buildings.end()) continue;
        const bool basemap = sourceLayer.second == "building";
        for (const auto& tile : found->second) {
            const TileJudgementKey tileKey{sourceLayerIdx, tile.id, tile.data.get()};
            auto prevIt = previous.find(tileKey);
            auto judgement = prevIt != previous.end() ? std::move(prevIt->second) : Judgement{};
            std::vector<const Reach*> near;
            const double n = std::pow(2.0, tile.id.z);
            const double minLng = tile.id.x / n * 360 - 180, maxLng = (tile.id.x + 1) / n * 360 - 180;
            const auto latOf = [&](double y) { return 360 / pi * std::atan(std::exp(pi - 2 * pi * y / n)) - 90; };
            const double maxLat = latOf(tile.id.y), minLat = latOf(tile.id.y + 1);
            for (const auto& r : reaches) {
                if (judgement.judged.contains(r.id)) continue;
                const auto& l = r.p->landmark;
                if (l.lng + r.reach / r.k >= minLng && l.lng - r.reach / r.k <= maxLng &&
                    l.lat + r.reach / metresPerDegreeLat >= minLat && l.lat - r.reach / metresPerDegreeLat <= maxLat) {
                    near.push_back(&r);
                }
            }
            if (near.empty() && judgement.keys) {
                for (const auto& r : reaches) judgement.judged.insert(r.id);
                tileJudgements.emplace(tileKey, std::move(judgement));
                continue;
            }
            const auto layer = tile.data->getLayer(sourceLayer.second);
            if (!layer) continue;
            const std::size_t count = layer->featureCount();
            if (!judgement.keys) {
                auto& keys = judgement.keys.emplace();
                keys.reserve(count);
                for (std::size_t i = 0; i < count; i++) {
                    const auto feature = layer->getFeature(i);
                    std::optional<std::string> key;
                    if (basemap) {
                        const auto id = feature->getID();
                        if (id.is<uint64_t>()) {
                            key = "#" + std::to_string(id.get<uint64_t>());
                        } else if (id.is<int64_t>()) {
                            key = "#" + std::to_string(id.get<int64_t>());
                        } else if (id.is<double>()) {
                            key = "#" + std::to_string(static_cast<uint64_t>(id.get<double>()));
                        }
                    } else if (const auto v = feature->getValue("id"); v && !v->is<NullValue>()) {
                        key = objects::jsString(*v);
                    }
                    keys.push_back(std::move(key));
                }
            }
            if (!near.empty()) {
                constexpr float kNoPoint = std::numeric_limits<float>::quiet_NaN();
                const bool buildPoints = !judgement.firstPoint;
                if (buildPoints) {
                    judgement.firstPoint.emplace(count, std::array<float, 2>{kNoPoint, kNoPoint});
                }
                auto& firstPoints = *judgement.firstPoint;
                for (std::size_t i = 0; i < count; i++) {
                    std::unique_ptr<const GeometryTileFeature> feature;
                    std::array<double, 2> first{};
                    if (buildPoints) {
                        feature = layer->getFeature(i);
                        if (feature->getType() != FeatureType::Polygon) continue;
                        const auto& geometries = feature->getGeometries();
                        if (geometries.empty() || geometries[0].empty()) continue;
                        const objects::TileFeature f{*feature, tile.id};
                        first = f.lngLat(geometries[0][0]);
                        firstPoints[i] = {static_cast<float>(first[0]), static_cast<float>(first[1])};
                    } else {
                        if (std::isnan(firstPoints[i][0])) continue;
                        first = {firstPoints[i][0], firstPoints[i][1]};
                    }
                    std::optional<std::vector<Ring>> rings;
                    for (const auto* r : near) {
                        const auto& l = r->p->landmark;
                        if (std::abs(first[0] - l.lng) * r->k > r->reach ||
                            std::abs(first[1] - l.lat) * metresPerDegreeLat > r->reach) {
                            continue;
                        }
                        if (!rings) {
                            if (!feature) feature = layer->getFeature(i);
                            const auto& geometries = feature->getGeometries();
                            const objects::TileFeature f{*feature, tile.id};
                            rings.emplace();
                            for (const auto& ring : geometries) {
                                Ring out;
                                out.reserve(ring.size());
                                for (const auto& point : ring) out.push_back(f.lngLat(point));
                                rings->push_back(std::move(out));
                            }
                        }
                        if (insideFootprint(l, *r->coverage, *rings)) judgement.inside[i].push_back(r->id);
                    }
                }
            }
            for (const auto& r : reaches) judgement.judged.insert(r.id);
            tileJudgements.emplace(tileKey, std::move(judgement));
        }
    }
    // Only buildings inside at least one landmark need a verdict; any piece of such a building outside clears it.
    mln::unordered_map<std::string_view, std::size_t> candidateRank;
    for (const auto& [tileKey, judgement] : tileJudgements) {
        if (!judgement.keys) continue;
        const auto& keys = *judgement.keys;
        for (const auto& [i, ids] : judgement.inside) {
            if (i >= keys.size() || !keys[i]) continue;
            std::size_t first = reaches.size();
            for (const auto& id : ids) {
                if (const auto at = rank.find(id); at != rank.end()) first = std::min(first, at->second);
            }
            if (first < reaches.size()) {
                candidateRank[*keys[i]] = first;
            }
        }
    }
    mln::unordered_set<std::string_view> rejected;
    if (!candidateRank.empty()) {
        for (const auto& [tileKey, judgement] : tileJudgements) {
            if (!judgement.keys) continue;
            const auto& keys = *judgement.keys;
            for (std::size_t i = 0; i < keys.size(); i++) {
                const auto& key = keys[i];
                if (!key) continue;
                const std::string_view sv = *key;
                if (!candidateRank.contains(sv) || rejected.contains(sv)) continue;
                std::size_t first = reaches.size();
                if (const auto in = judgement.inside.find(i); in != judgement.inside.end()) {
                    for (const auto& id : in->second) {
                        if (const auto at = rank.find(id); at != rank.end()) first = std::min(first, at->second);
                    }
                }
                if (first < reaches.size()) {
                    candidateRank[sv] = first;
                } else {
                    rejected.insert(sv);
                }
            }
        }
    }
    mln::unordered_set<std::string_view> placed;
    placed.reserve(reaches.size());
    for (const auto& r : reaches) placed.insert(r.p->landmark.id);
    // Clear any previously hidden building that is no longer inside (or has a piece outside in a current tile).
    bool hasUncandidateHidden = false;
    for (auto it = hiddenFor.begin(); it != hiddenFor.end();) {
        if (!placed.contains(it->second) || rejected.contains(it->first)) {
            it = hiddenFor.erase(it);
        } else if (const auto cand = candidateRank.find(it->first); cand != candidateRank.end()) {
            it->second = reaches[cand->second].p->landmark.id;
            ++it;
        } else {
            hasUncandidateHidden = true;
            ++it;
        }
    }
    if (hasUncandidateHidden) {
        for (const auto& [tileKey, judgement] : tileJudgements) {
            if (!judgement.keys) continue;
            for (const auto& key : *judgement.keys) {
                if (key && !candidateRank.contains(*key)) {
                    hiddenFor.erase(*key);
                }
            }
        }
    }
    for (const auto& [sv, idx] : candidateRank) {
        if (!rejected.contains(sv)) {
            hiddenFor[std::string(sv)] = reaches[idx].p->landmark.id;
        }
    }
    containedRefs.clear();
    containedIds.clear();
    for (const auto& [key, landmark] : hiddenFor) {
        if (key.starts_with("#")) {
            containedIds.push_back(std::stoull(key.substr(1)));
        } else {
            containedRefs.push_back(key);
        }
    }
}

void RenderLandmarkLayer::report() {
    const bool loading = std::ranges::any_of(placements, [&](const Placement& p) {
        const auto it = models.find(p.landmark.model);
        return it != models.end() && !it->second->failed && !it->second->parsed;
    });
    const auto now = Clock::now();
    if (loading) {
        if (!holding) holding = now;
        // Held on the frames' clock, not a timer: Android's render thread is not a RunLoop
        if (now - *holding < reportHold) {
            if (invalidate) invalidate();
            return;
        }
    }
    holding.reset();
    std::set<std::string> refs(containedRefs.begin(), containedRefs.end());
    std::vector<const landmarks::Landmark*> drawn;
    for (const auto& p : placements) {
        if (!ready(p.landmark.model)) continue;
        refs.insert(p.landmark.replaces.begin(), p.landmark.replaces.end());
        drawn.push_back(&p.landmark);
    }
    credits = landmarks::creditList(drawn);
    std::set<uint64_t> ids(containedIds.begin(), containedIds.end());
    std::string key;
    for (const auto& r : refs) key += r + " ";
    key += "|";
    for (const auto id : ids) key += std::to_string(id) + " ";
    if (key == replaced) return;
    replaced = key;
    for (const auto& target : impl().replaceable) {
        std::set<std::string> now_;
        if (target.second == "building") {
            for (const auto id : ids) now_.insert(std::to_string(id));
        } else {
            now_ = refs;
        }
        auto& before = marked[target];
        for (const auto& id : now_) {
            if (!before.contains(id)) changes.push_back({target.first, target.second, id, true});
        }
        for (const auto& id : before) {
            if (!now_.contains(id)) changes.push_back({target.first, target.second, id, false});
        }
        before = std::move(now_);
    }
}

void RenderLandmarkLayer::settle() {
    containedKey.clear();
    findContained();
    report();
}

void RenderLandmarkLayer::evict(TimePoint now) {
    if (now - evicted < evictEvery) return;
    evicted = now;
    std::set<std::string> wanted;
    for (const auto& p : shown) {
        wanted.insert(p.landmark.model);
        if (p.detailed) wanted.insert(p.landmark.detail->model);
    }
    std::vector<std::pair<std::string, std::shared_ptr<Model>>> idle;
    for (const auto& [file, model] : models) {
        if (model->uploaded && !wanted.contains(file)) idle.emplace_back(file, model);
    }
    std::ranges::sort(idle, [](const auto& a, const auto& b) { return a.second->used > b.second->used; });
    for (std::size_t i = 0; i < idle.size(); i++) {
        if (i < maxIdleModels && now - idle[i].second->used < evictAfter) continue;
        models.erase(idle[i].first);
        stale = true;
    }
}

void RenderLandmarkLayer::uploadModels(gfx::Context& context, bool cameraMoving) {
    int uploadedThisFrame = 0;
    for (auto& [file, model] : models) {
        if (model->uploaded || !model->parsed) continue;
        if (cameraMoving && uploadedThisFrame >= 1) {
            if (invalidate) invalidate();
            break;
        }
        ++uploadedThisFrame;
        const auto& parsed = *model->parsed;
        model->textures.assign(parsed.batches.size(), nullptr);
        for (std::size_t b = 0; b < parsed.batches.size(); b++) {
            const auto& batch = parsed.batches[b];
            for (const auto& chunk : batch.chunks) {
                auto vertices = std::make_shared<gfx::VertexVector<LandmarkVertex>>();
                vertices->reserve(chunk.vertices.size());
                for (const auto& v : chunk.vertices) vertices->emplace_back(v);
                model->parts.push_back({.vertices = std::move(vertices),
                                        .indices = std::make_shared<gfx::IndexVectorBase>(std::vector<uint16_t>(chunk.indices)),
                                        .vertexCount = chunk.vertices.size(),
                                        .indexCount = chunk.indices.size(),
                                        .batch = b});
            }
            if (!batch.image || !batch.image->valid()) continue;
            auto texture = context.createTexture2D();
            texture->setSamplerConfiguration({.filter = gfx::TextureFilterType::Linear,
                                              .wrapU = gfx::TextureWrapType::Repeat,
                                              .wrapV = gfx::TextureWrapType::Repeat,
                                              .maxAnisotropy = 8,
                                              .mipmapped = true});
            texture->setFormat(gfx::TexturePixelType::RGBA, gfx::TextureChannelDataType::UnsignedByte);
            texture->upload(batch.image->data.get(), batch.image->size);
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
            model->textures[b] = std::move(texture);
        }
        if (!parsed.halos.empty()) {
            auto halos = std::make_shared<gfx::VertexVector<GlowInstance>>();
            for (std::size_t i = 0; i + haloFloats <= parsed.halos.size(); i += haloFloats) {
                const float* h = parsed.halos.data() + i;
                halos->emplace_back(GlowInstance{.centre = {h[0], h[1], h[2]},
                                                 .u = {h[3], h[4], h[5]},
                                                 .v = {h[6], h[7], h[8]},
                                                 .glow = {h[9], h[10], h[11], h[12]},
                                                 .kind = {h[13], h[14]}});
            }
            model->halos = std::move(halos);
        }
        if (!parsed.pools.empty()) model->pools = light_pools::instances(parsed.pools);
        if (!parsed.glows.empty()) model->glows = light_pools::instances(parsed.glows);
        model->uploaded = true;
        modelVersion++;
    }
}

void RenderLandmarkLayer::build(gfx::Context& context, bool full) {
    castsChanged = true;
    const auto keyOf = [](const Placement& p, const Model* model) {
        return p.landmark.id + ":" + std::to_string(reinterpret_cast<uintptr_t>(model)) + ":" +
               std::to_string(p.landmark.entrances.size());
    };
    std::unordered_map<std::string, std::size_t> wanted;
    for (std::size_t i = 0; i < shown.size(); i++) {
        if (const auto* model = drawnModel(shown[i])) full |= !wanted.emplace(keyOf(shown[i], model), i).second;
    }
    for (std::size_t pass = 0; pass < 2; pass++) {
        if (!castGroups[pass]) {
            castGroups[pass] = context.createLayerGroup(layerIndex, /*initialCapacity=*/16, getID() + "/cast", false);
        }
    }
    if (!lightsGroup) lightsGroup = context.createLayerGroup(layerIndex, /*initialCapacity=*/16, getID() + "/lights", false);
    const std::array<std::shared_ptr<LayerGroupBase>*, 4> groups{&layerGroup, &castGroups[0], &castGroups[1], &lightsGroup};
    if (full) {
        items.clear();
        for (auto* g : groups) {
            if (*g) (*g)->clearDrawables();
        }
        opaquePriority = 0;
    } else {
        // Each landmark keeps its drawables while it is drawn with the same model: only those that left are dropped
        std::unordered_set<const gfx::Drawable*> dropped;
        std::erase_if(items, [&](DrawItem& item) {
            const auto it = wanted.find(item.key);
            if (it == wanted.end()) {
                dropped.insert(item.drawable);
                return true;
            }
            item.placement = it->second;
            return false;
        });
        for (auto* g : groups) {
            if (*g && !dropped.empty()) {
                static_cast<LayerGroup&>(**g).removeDrawablesIf(
                    [&](gfx::Drawable& drawable) { return dropped.contains(&drawable); });
            }
        }
    }
    std::unordered_set<std::string> held;
    for (const auto& item : items) held.insert(item.key);
    auto& group = static_cast<LayerGroup&>(*layerGroup);
    const auto& options = *impl().options;
    const bool ghost = options.opacity < 1;
    const bool night = flavor.night > 0;
    auto& priority = opaquePriority;
    for (std::size_t pi_ = 0; pi_ < shown.size(); pi_++) {
        const auto& p = shown[pi_];
        const auto* model = drawnModel(p);
        if (!model) continue;
        const auto key = keyOf(p, model);
        if (held.contains(key)) continue;
        const auto& parsed = *model->parsed;
        const auto rank = static_cast<gfx::DrawPriority>(std::ranges::find(glassOrder, pi_) - glassOrder.begin());
        for (const auto& part : model->parts) {
            const auto& batch = parsed.batches[part.batch];
            std::array<float, 128> materials{};
            for (std::size_t m = 0; m < batch.materials.size() && m < maxBatchMaterials; m++) {
                const auto& [color, name] = batch.materials[m];
                const auto c = materialColor(name, color, flavor.surfaces);
                const auto light = materialEmission(name, night);
                const float k = light ? light->intensity : 0;
                const RGB glow = light ? light->glow : RGB{0, 0, 0};
                for (int i = 0; i < 3; i++) {
                    materials[m * 4 + i] = c[i];
                    materials[64 + m * 4 + i] = static_cast<float>(std::pow(glow[i], 2.2)) * k;
                }
                materials[64 + m * 4 + 3] = static_cast<float>(materialRole(name));
            }
            const auto texture = model->textures[part.batch] ? model->textures[part.batch] : white;
            const auto attributesFor = [&] {
                auto attributes = context.createVertexAttributeArray();
                const auto share = [&](std::size_t id, std::size_t offset, gfx::AttributeDataType type) {
                    if (const auto& attr = attributes->set(id)) {
                        attr->setSharedRawData(part.vertices, static_cast<uint32_t>(offset), 0, sizeof(LandmarkVertex), type);
                    }
                };
                share(idLandmarkPositionVertexAttribute, offsetof(LandmarkVertex, position), gfx::AttributeDataType::Float3);
                share(idLandmarkNormalVertexAttribute, offsetof(LandmarkVertex, normal), gfx::AttributeDataType::Float3);
                share(idLandmarkUVVertexAttribute, offsetof(LandmarkVertex, uv), gfx::AttributeDataType::Float2);
                share(idLandmarkMaterialVertexAttribute, offsetof(LandmarkVertex, material), gfx::AttributeDataType::Float);
                share(idLandmarkFloodlightVertexAttribute, offsetof(LandmarkVertex, floodlight), gfx::AttributeDataType::Float);
                return attributes;
            };
            const SegmentBase segment{0, 0, part.vertexCount, part.indexCount};
            const bool glass = batch.opacity < 1;
            // Opaque, then glass: its far side first where it has one, then its near side; see `drawGlass`.
            std::vector<std::pair<gfx::CullFaceMode, bool>> passes;
            if (!glass) {
                passes.emplace_back(batch.doubleSided ? gfx::CullFaceMode::disabled()
                                                      : gfx::CullFaceMode{.enabled = true,
                                                                          .side = gfx::CullFaceSideType::Back,
                                                                          .winding = gfx::CullFaceWindingType::CounterClockwise},
                                    false);
            } else {
                if (batch.doubleSided) {
                    passes.emplace_back(gfx::CullFaceMode{.enabled = true,
                                                          .side = gfx::CullFaceSideType::Front,
                                                          .winding = gfx::CullFaceWindingType::CounterClockwise},
                                        true);
                }
                passes.emplace_back(gfx::CullFaceMode{.enabled = true,
                                                      .side = gfx::CullFaceSideType::Back,
                                                      .winding = gfx::CullFaceWindingType::CounterClockwise},
                                    true);
            }
            for (std::size_t k = 0; k < passes.size(); k++) {
                auto builder = context.createDrawableBuilder(getID());
                if (!builder) return;
                builder->setShader(shader);
                builder->setIs3D(true);
                builder->setRenderPass(RenderPass::Translucent);
                builder->setEnableColor(true);
                builder->setColorMode(gfx::ColorMode::alphaBlended());
                builder->setCullFaceMode(passes[k].first);
                builder->setEnableStencil(false);
                builder->setEnableDepth(true);
                builder->setDepthType(ghost || glass ? gfx::DepthMaskType::ReadOnly : gfx::DepthMaskType::ReadWrite);
                builder->setVertexAttributes(attributesFor());
                builder->setRawVertices({}, part.vertexCount, gfx::AttributeDataType::Float3);
                builder->setSegments(gfx::Triangles(), part.indices, &segment, 1);
                builder->setTexture(texture, idLandmarkMaskTexture);
                builder->flush(context);
                for (auto& drawable : builder->clearDrawables()) {
                    // Glass after every opaque model, the farthest first; see `updateUniforms`.
                    drawable->setDrawPriority(glass ? glassPriority + rank * 1000 + static_cast<gfx::DrawPriority>(k) : priority++);
                    items.push_back({drawable.get(), pi_, part.batch, DrawItem::Kind::Main, materials, key});
                    group.addDrawable(std::move(drawable));
                }
            }
            if (glass || !castShader) continue;
            for (std::size_t pass = 0; pass < 2; pass++) {
                if (!castGroups[pass]) continue;
                const bool sun = pass == 0;
                auto builder = context.createDrawableBuilder(getID() + "/cast");
                if (!builder) return;
                builder->setShader(castShader);
                builder->setIs3D(true);
                builder->setRenderPass(RenderPass::Translucent);
                builder->setEnableStencil(false);
                builder->setCullFaceMode(gfx::CullFaceMode::disabled());
                builder->setEnableColor(!sun);
                builder->setEnableDepth(sun);
                if (sun) builder->setDepthType(gfx::DepthMaskType::ReadWrite);
                builder->setColorMode(sun ? gfx::ColorMode::unblended()
                                          : gfx::ColorMode{.blendFunction = gfx::ColorMode::Max{},
                                                           .blendColor = {},
                                                           .mask = {true, true, true, true}});
                builder->setVertexAttributes(attributesFor());
                builder->setRawVertices({}, part.vertexCount, gfx::AttributeDataType::Float3);
                builder->setSegments(gfx::Triangles(), part.indices, &segment, 1);
                builder->setTexture(texture, idLandmarkMaskTexture);
                builder->flush(context);
                for (auto& drawable : builder->clearDrawables()) {
                    if (sun) {
                        drawable->setDepthBias(gfx::Drawable::DepthBias{.slope = 1.5f, .constant = 2.0f});
                        drawable->setDepthModeOverride(gfx::DepthMode{
                            .func = gfx::DepthFunctionType::Less, .mask = gfx::DepthMaskType::ReadWrite, .range = {0, 1}});
                    }
                    items.push_back({drawable.get(), pi_, part.batch, sun ? DrawItem::Kind::Sun : DrawItem::Kind::Seed, materials, key});
                    static_cast<LayerGroup&>(*castGroups[pass]).addDrawable(std::move(drawable));
                }
            }
        }
        if (!night) continue;
        // The pools its lamps and signs throw, into the lamplight; the glow round each bulb, after the models.
        if (auto pools = lightsGroup ? light_pools::build(context, poolShader, getID() + "/pools", model->pools, false)
                                     : nullptr) {
            items.push_back({pools.get(), pi_, 0, DrawItem::Kind::Pool, {}, key});
            static_cast<LayerGroup&>(*lightsGroup).addDrawable(std::move(pools));
        }
        if (auto glows = light_pools::build(context, poolShader, getID() + "/bulbs", model->glows, true)) {
            glows->setDrawPriority(2'000'000'000 + static_cast<gfx::DrawPriority>(pi_ * 3 + 2));
            items.push_back({glows.get(), pi_, 0, DrawItem::Kind::LampGlow, {}, key});
            group.addDrawable(std::move(glows));
        }
        // Door glows and sign halos at night, after the models; additive, tested against depth, never writing it.
        if (!glowShader) continue;
        std::vector<std::pair<std::shared_ptr<gfx::VertexVectorBase>, std::size_t>> glows;
        if (!p.landmark.entrances.empty()) {
            auto doors = std::make_shared<gfx::VertexVector<GlowInstance>>();
            for (const auto& e : p.landmark.entrances) doors->emplace_back(GlowInstance{.centre = e, .u = {}, .v = {}, .glow = {}, .kind = {}});
            glows.emplace_back(std::move(doors), 0);
        }
        if (model->halos) glows.emplace_back(model->halos, 1);
        for (const auto& [instances, mode] : glows) {
            auto attributes = context.createVertexAttributeArray();
            if (const auto& attr = attributes->set(idLandmarkCornerVertexAttribute)) {
                attr->setSharedRawData(corners, 0, 0, sizeof(std::array<float, 2>), gfx::AttributeDataType::Float2);
            }
            auto instanceAttributes = context.createVertexAttributeArray();
            const auto share = [&](std::size_t id, std::size_t offset, gfx::AttributeDataType type) {
                if (const auto& attr = instanceAttributes->set(id)) {
                    attr->setSharedRawData(instances, static_cast<uint32_t>(offset), 0, sizeof(GlowInstance), type);
                }
            };
            share(idLandmarkCentreInstanceAttribute, offsetof(GlowInstance, centre), gfx::AttributeDataType::Float3);
            share(idLandmarkUInstanceAttribute, offsetof(GlowInstance, u), gfx::AttributeDataType::Float3);
            share(idLandmarkVInstanceAttribute, offsetof(GlowInstance, v), gfx::AttributeDataType::Float3);
            share(idLandmarkGlowInstanceAttribute, offsetof(GlowInstance, glow), gfx::AttributeDataType::Float4);
            share(idLandmarkKindInstanceAttribute, offsetof(GlowInstance, kind), gfx::AttributeDataType::Float2);
            auto builder = context.createDrawableBuilder(getID() + "/glow");
            if (!builder) return;
            builder->setShader(glowShader);
            builder->setIs3D(true);
            builder->setRenderPass(RenderPass::Translucent);
            builder->setEnableColor(true);
            builder->setColorMode(gfx::ColorMode::additive());
            builder->setCullFaceMode(gfx::CullFaceMode::disabled());
            builder->setEnableStencil(false);
            builder->setEnableDepth(true);
            builder->setDepthType(gfx::DepthMaskType::ReadOnly);
            builder->setVertexAttributes(std::move(attributes));
            builder->setInstanceAttributes(std::move(instanceAttributes));
            builder->setRawVertices({}, 4, gfx::AttributeDataType::Float2);
            const SegmentBase segment{0, 0, 4, 6, 0, instances->getRawCount()};
            builder->setSegments(gfx::Triangles(), cornerIndices, &segment, 1);
            builder->flush(context);
            for (auto& drawable : builder->clearDrawables()) {
                drawable->setDrawPriority(2'000'000'000 + static_cast<gfx::DrawPriority>(pi_ * 3 + mode));
                items.push_back({drawable.get(), pi_, mode, DrawItem::Kind::Glow, {}, key});
                group.addDrawable(std::move(drawable));
            }
        }
    }
}

void RenderLandmarkLayer::updateUniforms(gfx::Context& context, const TransformState& state, const PaintParameters& paint) {
    const auto* terrain = paint.terrain;
    const double worldSize = Projection::worldSize(state.getScale());
    const auto centre = state.getLatLng();
    const double metresPerUnit = util::M2PI * util::EARTH_RADIUS_M * std::cos(centre.latitude() * pi / 180);
    mat4 camera;
    // The extrusions' projection, so the two compare depths: near-clipped off terrain, remapped to [0, 1] on it.
    const auto& projection = terrain ? paint.transformParams.projMatrix : paint.transformParams.nearClippedProjMatrix;
    matrix::scale(camera, projection, worldSize, worldSize, metresPerUnit);
#if !MLN_RENDER_BACKEND_OPENGL
    if (terrain) matrix::remapClipZToUnitRange(camera);
#endif
    const auto light = FillExtrusionBucket::lightPosition(paint.evaluatedLight, state);
    const auto& options = *impl().options;
    props = {.light = {light[0], light[1], light[2], FillExtrusionBucket::lightIntensity(paint.evaluatedLight)},
             .flavor = {flavor.harmonyFloor, flavor.harmonyNeutral, std::clamp(options.opacity, 0.0f, 1.0f), flavor.night},
             .foliage_alt = {flavor.surfaces.foliageAlt[0], flavor.surfaces.foliageAlt[1], flavor.surfaces.foliageAlt[2], 0}};
    layerGroup->mutableUniformBuffers().createOrUpdate(idLandmarkPropsUBO, &props, context);
    if (!ownShadingUBO) {
        ShadingUBO own{};
        own.glass = {flavor.glass[0], flavor.glass[1], flavor.glass[2], flavor.glassMix};
        own.window_light = {flavor.windowLight[0], flavor.windowLight[1], flavor.windowLight[2], flavor.windowGlow};
        own.facade = {flavor.night, flavor.litScale, 0, 0};
        own.shade_flags = {0, 1, 1, 0};
        ownShadingUBO = context.createUniformBuffer(&own, sizeof(own));
    }
    layerGroup->mutableUniformBuffers().set(idLandmarkShadingUBO, shadingUBO ? shadingUBO : ownShadingUBO);

    // Out of sight, a model is left out; its shadow is still cast from the sun's map.
    const auto& size = state.getSize();
    const double lean = 1 + std::tan(std::min(util::rad2deg(state.getPitch()), 85.0) * pi / 180);
    std::array<double, 4> bounds{-180, -90, 180, 90};
    if (size.width > 0 && size.height > 0) {
        const double focal = state.getCameraToCenterDistance();
        const double horizon = std::tan(pi / 2 - state.getPitch()) * focal * 0.85;
        const double top = std::clamp(size.height / 2.0 - horizon, 0.0, static_cast<double>(size.height));
        bounds = {180, 90, -180, -90};
        for (const auto& [sx, sy] : std::array<std::array<double, 2>, 4>{
                 {{0, top}, {double(size.width), top}, {double(size.width), double(size.height)}, {0, double(size.height)}}}) {
            const auto at = state.screenCoordinateToLatLng({sx, sy});
            bounds = {std::min(bounds[0], at.longitude()), std::min(bounds[1], at.latitude()),
                      std::max(bounds[2], at.longitude()), std::max(bounds[3], at.latitude())};
        }
    }
    const double seconds = options.reducedMotion
                               ? 0
                               : std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
    moving = false;
    std::vector<bool> onScreen(shown.size(), false);
    for (std::size_t i = 0; i < shown.size(); i++) {
        const auto& p = shown[i];
        const auto* drawn = drawnModel(p);
        if (!drawn) continue;
        const double metres = drawn->parsed->reach * p.landmark.scale * lean;
        const double dLat = metres / metresPerDegreeLat;
        const double dLng = metres / (metresPerDegree * std::max(0.01, std::cos(p.landmark.lat * pi / 180)));
        onScreen[i] = p.landmark.lng >= bounds[0] - dLng && p.landmark.lng <= bounds[2] + dLng &&
                      p.landmark.lat >= bounds[1] - dLat && p.landmark.lat <= bounds[3] + dLat;
        auto& model = const_cast<Model&>(*drawn);
        if (model.parsed->glb.animation && model.poseAt != seconds) {
            model.pose = objects::poseGlb(*model.parsed->glb.animation, seconds);
            model.poseAt = seconds;
        }
        if (model.parsed->glb.animation && !options.reducedMotion && onScreen[i]) moving = true;
    }
    for (const auto& item : items) {
        if (item.kind == DrawItem::Kind::Main || item.kind == DrawItem::Kind::Glow || item.kind == DrawItem::Kind::LampGlow) {
            item.drawable->setEnabled(onScreen[item.placement]);
        }
    }
    std::copy(camera.begin(), camera.end(), frameCamera.begin());
    billboard = light_pools::billboardScale(state.getZoom(), state.getFieldOfView(), size.width, size.height);
    if (!paint.shading) writeDrawables(context);
    // Translucent drawables test the 3D layers' depth without writing it.
    const auto range = paint.depthModeFor3D().range;
    static_cast<LayerGroup&>(*layerGroup).visitDrawables([&](gfx::Drawable& drawable) {
        if (drawable.getDrawPriority() >= glassPriority || options.opacity < 1) {
            drawable.setDepthModeOverride(gfx::DepthMode{
                .func = gfx::DepthFunctionType::LessEqual, .mask = gfx::DepthMaskType::ReadOnly, .range = range});
        }
    });
}

void RenderLandmarkLayer::writeDrawables(gfx::Context& context) {
    for (const auto& item : items) {
        if (item.kind == DrawItem::Kind::Sun || item.kind == DrawItem::Kind::Seed || item.kind == DrawItem::Kind::Pool) continue;
        if (!item.drawable->getEnabled()) continue;
        const auto& p = shown[item.placement];
        const auto* model = drawnModel(p);
        if (!model) continue;
        const auto anchored = anchorMatrix(frameCamera, p.x, p.y, p.z, p.perMetre);
        const auto local = localMatrix(p.landmark.bearing, p.landmark.scale);
        if (item.kind == DrawItem::Kind::LampGlow) {
            const auto ubo = light_pools::uniforms(
                anchored, local, static_cast<float>(p.landmark.scale * p.perMetre), billboard);
            item.drawable->mutableUniformBuffers().createOrUpdate(idLightPoolUBO, &ubo, context);
            continue;
        }
        if (item.kind == DrawItem::Kind::Glow) {
            const bool doors = item.batch == 0;
            const auto glow = entranceGlowColor();
            const LandmarkGlowUBO ubo{.matrix = anchored,
                                      .local = local,
                                      .glow = doors ? std::array<float, 4>{glow[0], glow[1], glow[2], entranceGlowOpacity}
                                                    : std::array<float, 4>{0, 0, 0, neonHaloOpacity},
                                      .params = {doors ? 0.0f : 1.0f, glowRadius, static_cast<float>(p.elevated.floor), 0}};
            item.drawable->mutableUniformBuffers().createOrUpdate(idLandmarkGlowUBO, &ubo, context);
            continue;
        }
        const auto& batch = model->parsed->batches[item.batch];
        const auto* low = models.at(p.landmark.model)->parsed.get();
        const auto eye = eyeOf(anchored);
        const double height = model->parsed->height * p.landmark.scale;
        const double seed = seedOf(p.landmark.id);
        const auto& palette = paletteFor(flavor, seed);
        const int kind = model->parsed->kind == Kind::Building ? 0 : 1;
        LandmarkDrawableUBO ubo{};
        ubo.matrix = anchored;
        ubo.sun = sunLight ? anchorMatrix(*sunLight, p.x, p.y, p.z, p.perMetre) : identity16;
        ubo.light_uv = lightsUV ? anchorMatrix(*lightsUV, p.x, p.y, p.z, p.perMetre) : identity16;
        ubo.node = batch.node >= 0 && model->pose.contains(batch.node) ? model->pose.at(batch.node) : identity16;
        ubo.local = local;
        ubo.turn = localMatrix(p.landmark.bearing, 1);
        ubo.bounds = {static_cast<float>(low->footprint.minX), static_cast<float>(low->footprint.minZ),
                      static_cast<float>(low->footprint.maxX), static_cast<float>(low->footprint.maxZ)};
        ubo.eye = {eye[0], eye[1], eye[2], static_cast<float>(height)};
        ubo.ground = p.ground;
        ubo.place = {static_cast<float>(p.elevated.groundAt), static_cast<float>(p.elevated.floor),
                     static_cast<float>(p.landmark.scale), height > crownMinHeight ? static_cast<float>(crownShare) : 0.0f};
        ubo.look = {static_cast<float>(seed), flavor.harmony[kind], flavor.lift[kind], flavor.tone[kind]};
        ubo.palette = {palette[0], palette[1], palette[2], batch.painted ? 1.0f : 0.0f};
        ubo.draw = {batch.panes ? 1.0f : 0.0f, batch.cutoff, batch.opacity, 0};
        std::copy(item.materials.begin(), item.materials.begin() + 64, ubo.colors.begin());
        std::copy(item.materials.begin() + 64, item.materials.end(), ubo.emissions.begin());
        item.drawable->mutableUniformBuffers().createOrUpdate(idLandmarkDrawableUBO, &ubo, context);
    }
}

void RenderLandmarkLayer::update(gfx::ShaderRegistry& shaders,
                                 gfx::Context& context,
                                 const TransformState& state,
                                 const std::shared_ptr<UpdateParameters>& parameters,
                                 const PaintParameters& paint,
                                 const RenderTree&,
                                 UniqueChangeRequestVec& changeRequests) {
    sunLight.reset();
    lightsUV.reset();
    shadingUBO.reset();
    if (!impl().options || !impl().scene) return;
    if (!draws()) {
        publishBuildings();
        return;
    }
    if (!shader) shader = context.getGenericShader(shaders, "LandmarkShader", gfx::ProjectionVariant::Mercator);
    if (!castShader) castShader = context.getGenericShader(shaders, "LandmarkCastShader", gfx::ProjectionVariant::Mercator);
    if (!glowShader) glowShader = context.getGenericShader(shaders, "LandmarkGlowShader", gfx::ProjectionVariant::Mercator);
    if (!poolShader) poolShader = context.getGenericShader(shaders, "LightPoolShader", gfx::ProjectionVariant::Mercator);
    if (!shader) return;
    if (!layerGroup) {
        auto group = context.createLayerGroup(layerIndex, /*initialCapacity=*/64, getID(), /*renderToTerrain=*/false);
        if (!group) return;
        setLayerGroup(std::move(group), changeRequests);
    }
    if (!white) {
        white = context.createTexture2D();
        const std::array<uint8_t, 4> pixel{255, 255, 255, 255};
        white->setFormat(gfx::TexturePixelType::RGBA, gfx::TextureChannelDataType::UnsignedByte);
        white->upload(pixel.data(), Size{1, 1});
        auto quad = std::make_shared<gfx::VertexVector<std::array<float, 2>>>();
        for (const auto& c : {std::array<float, 2>{-1, -1}, {1, -1}, {-1, 1}, {1, 1}}) quad->emplace_back(c);
        corners = std::move(quad);
        cornerIndices = std::make_shared<gfx::IndexVectorBase>(std::vector<uint16_t>{0, 1, 2, 1, 3, 2});
    }
    const auto& options = impl().options;
    if (flavorOptions != options) {
        flavor = flavorOf(options->dark, options->surfaces);
        flavorOptions = options;
        ownShadingUBO.reset();
        stale = true;
    }
    // Landmarks stand on the Mercator ground; the globe hands over to it well below their zooms.
    if (state.isGlobeRendering()) {
        if (!items.empty()) removeAllDrawables();
        return;
    }

    std::map<CanonicalTileID, std::shared_ptr<const LandmarkBucket>> present;
    if (renderTiles) {
        for (const RenderTile& tile : *renderTiles) {
            const auto& id = tile.getOverscaledTileID().canonical;
            if (const auto* data = tile.getLayerRenderData(*baseImpl); data && data->bucket) {
                present[id] = std::static_pointer_cast<const LandmarkBucket>(data->bucket);
            }
        }
    }
    buckets = std::move(present);

    const auto now = Clock::now();
    const auto* terrain = paint.terrain;
    updateBare(*parameters, paint);
    ground = paint.landmarkGround;
    const std::string nextGround =
        terrain ? std::to_string(terrain->getExaggeration()) + "|" +
                      std::to_string(reinterpret_cast<uintptr_t>(terrain->getElevationIndex().get())) + "|" +
                      std::to_string(bareRevision)
                : "flat";
    std::string key = terrain ? "terrain" : "flat";
    for (const auto& [id, bucket] : buckets) key += "#" + std::to_string(reinterpret_cast<uintptr_t>(bucket.get()));
    quality = parameters->renderQuality;
    key += "@" + std::to_string(static_cast<int>(quality)) + "/" + std::to_string(modelVersion) + "/" +
           std::to_string(reinterpret_cast<uintptr_t>(options.get()));
    {
        // Parsed models change the footprint the ground is read over.
        std::size_t parsedCount = 0;
        for (const auto& [file, model] : models) parsedCount += model->parsed ? 1 : 0;
        key += "/" + std::to_string(parsedCount);
    }
    const double zoom = state.getZoom();
    const bool zoomCrossed = zoom < gatherZoomLow || zoom >= gatherZoomHigh ||
                             (gatherHasCarried && std::abs(zoom - gatherZoom) >= 0.25);
    const bool continuous = parameters->mode == MapMode::Continuous;
    const auto camC = state.getLatLng();
    const bool camMovedNow =
        state.isChanging() ||
        (!std::isnan(lastCamLat) &&
         (std::abs(camC.latitude() - lastCamLat) > 1e-7 || std::abs(camC.longitude() - lastCamLng) > 1e-7 ||
          std::abs(state.getZoom() - lastCamZoom) > 1e-4 || std::abs(state.getPitch() - lastCamPitch) > 1e-4 ||
          std::abs(state.getBearing() - lastCamBearing) > 1e-4));
    lastCamLat = camC.latitude();
    lastCamLng = camC.longitude();
    lastCamZoom = state.getZoom();
    lastCamPitch = state.getPitch();
    lastCamBearing = state.getBearing();
    if (camMovedNow) {
        lastCameraMoveTime = now;
        cameraEverMoved = true;
    }
    constexpr auto gestureCooldown = Milliseconds(400);
    const bool cameraMoving =
        continuous && (camMovedNow || (cameraEverMoved && (now - lastCameraMoveTime) < gestureCooldown));
    constexpr auto movingGatherInterval = Milliseconds(1000);
    const bool throttleGather =
        cameraMoving && !gatheredKey.empty() && (now - lastGatherTime) < movingGatherInterval;
    if (key != gatheredKey || stale || zoomCrossed || gatherDeferred) {
        if (throttleGather) {
            gatherDeferred = true;
            if (invalidate) invalidate();
        } else {
            const bool groundChanged = nextGround != groundKey || stale;
            gatheredKey = key;
            groundKey = nextGround;
            lastBareRevision = bareRevision;
            lastGatherTime = now;
            gatherDeferred = false;
            gather(state, paint, groundChanged);
        }
    } else if (nextGround != groundKey) {
        if (throttleGather) {
            gatherDeferred = true;
            if (invalidate) invalidate();
        } else {
            groundKey = nextGround;
            const bool bareChanged = bareRevision != lastBareRevision;
            lastBareRevision = bareRevision;
            lastGatherTime = now;
            restand(paint, bareChanged);
        }
    }
    for (const auto& p : shown) {
        load(p.landmark.model, now, parameters->fileSource);
        if (p.detailed) load(p.landmark.detail->model, now, parameters->fileSource);
    }
    linger(now);
    evict(now);
    uploadModels(context, cameraMoving);
    publishGround();

    std::string contained = std::to_string(placementsVersion) + "|" + std::to_string(modelVersion);
    for (const auto& [sourceLayer, sourceKey] : impl().scene->keys) contained += "#" + sourceKey;
    if (contained != containedKey || containedDeferred) {
        if (cameraMoving) {
            containedDeferred = true;
            if (invalidate) invalidate();
        } else {
            containedKey = contained;
            containedDeferred = false;
            findContained();
        }
    }
    // What is reported changes only with the placements, what they contain and the models parsed
    const auto parsedModels = std::ranges::count_if(models,
                                                    [](const auto& model) { return model.second->parsed != nullptr; });
    contained += "|" + std::to_string(models.size()) + "/" + std::to_string(parsedModels);
    if (holding || contained != reportedKey) {
        reportedKey = std::move(contained);
        report();
    }
    if (!changes.empty() && invalidate) invalidate();


    // Glass is drawn farthest first: a change in that order ranks the glass drawables again, keeping them.
    std::vector<std::size_t> previousGlassOrder = std::move(glassOrder);
    {
        const auto centre = state.getLatLng();
        std::vector<std::size_t> order;
        for (std::size_t i = 0; i < shown.size(); i++) {
            const auto* model = drawnModel(shown[i]);
            if (model && std::ranges::any_of(model->parsed->batches, [](const auto& b) { return b.opacity < 1; })) {
                order.push_back(i);
            }
        }
        const auto away = [&](std::size_t i) {
            const auto& l = shown[i].landmark;
            return std::pow(l.lng - centre.longitude(), 2) + std::pow(l.lat - centre.latitude(), 2);
        };
        std::ranges::stable_sort(order, [&](std::size_t a, std::size_t b) { return away(a) > away(b); });
        glassOrder = std::move(order);
    }
    // The drawables hold each landmark's model and doors, and take where it stands from the uniforms each frame: a
    // gather that only stands the same landmarks on new ground builds none again.
    // Each landmark's drawables are kept while it is drawn with the same model; other options build them all
    std::string drawKey = std::to_string(reinterpret_cast<uintptr_t>(options.get())) + "|";
    for (const auto& p : shown) {
        const auto* model = drawnModel(p);
        drawKey += "#" + p.landmark.id + ":" + std::to_string(reinterpret_cast<uintptr_t>(model)) + ":" +
                   std::to_string(p.landmark.entrances.size());
    }
    if (drawKey != builtKey || stale) {
        const bool full = stale || drawKey.substr(0, drawKey.find('|')) != builtKey.substr(0, builtKey.find('|'));
        builtKey = drawKey;
        stale = false;
        build(context, full);
        rankGlass();
    } else if (glassOrder != previousGlassOrder) {
        rankGlass();
    }
    updateUniforms(context, state, paint);
    if (moving && invalidate) invalidate();
}

void RenderLandmarkLayer::rankGlass() {
    if (!layerGroup) return;
    std::unordered_map<const gfx::Drawable*, std::size_t> placementOf;
    for (const auto& item : items) {
        if (item.kind == DrawItem::Kind::Main) placementOf.emplace(item.drawable, item.placement);
    }
    // Taken out and put back in by priority, so each lands at its new rank
    static_cast<LayerGroup&>(*layerGroup).removeDrawablesIf([&](gfx::Drawable& drawable) {
        const auto priority = drawable.getDrawPriority();
        const auto placement = placementOf.find(&drawable);
        if (priority < glassPriority || priority >= 2'000'000'000 || placement == placementOf.end()) return false;
        const auto rank = static_cast<gfx::DrawPriority>(std::ranges::find(glassOrder, placement->second) -
                                                         glassOrder.begin());
        drawable.setDrawPriority(glassPriority + rank * 1000 + (priority - glassPriority) % 1000);
        return false;
    });
}

bool RenderLandmarkLayer::hasCasts() const {
    return draws() && std::ranges::any_of(items, [](const DrawItem& i) { return i.kind == DrawItem::Kind::Sun; });
}

void RenderLandmarkLayer::castKey(std::vector<double>& key) const {
    key.push_back(static_cast<double>(version));
    key.push_back(static_cast<double>(modelVersion));
    key.push_back(static_cast<double>(items.size()));
    key.push_back(flavor.night);
    if (moving) {
        const double ms = std::chrono::duration<double, std::milli>(Clock::now().time_since_epoch()).count();
        key.push_back(std::floor(ms / castPoseMs));
    }
}

void RenderLandmarkLayer::drawCast(
    bool sun, RenderOrchestrator& orchestrator, PaintParameters& parameters, const shading::Mat4& toClip, double) {
    auto& group = castGroups[sun ? 0 : 1];
    if (!group || group->empty()) return;
    Mat clip;
    std::copy(toClip.begin(), toClip.end(), clip.begin());
    const auto kind = sun ? DrawItem::Kind::Sun : DrawItem::Kind::Seed;
    for (const auto& item : items) {
        if (item.kind != kind) continue;
        const auto& p = shown[item.placement];
        const auto* model = drawnModel(p);
        if (!model) continue;
        const auto& batch = model->parsed->batches[item.batch];
        const auto* low = models.at(p.landmark.model)->parsed.get();
        LandmarkDrawableUBO ubo{};
        auto m = anchorMatrix(clip, p.x, p.y, p.z, p.perMetre);
#if !MLN_RENDER_BACKEND_OPENGL
        // Metal and the others clip z to [0, 1]: the depth the receivers compare is the GL clip z, halved and lifted
        for (int c = 0; c < 4; c++) m[c * 4 + 2] = (m[c * 4 + 2] + m[c * 4 + 3]) * 0.5f;
#endif
        ubo.matrix = m;
        ubo.sun = identity16;
        ubo.light_uv = identity16;
        ubo.node = batch.node >= 0 && model->pose.contains(batch.node) ? model->pose.at(batch.node) : identity16;
        ubo.local = localMatrix(p.landmark.bearing, p.landmark.scale);
        ubo.turn = localMatrix(p.landmark.bearing, 1);
        ubo.bounds = {static_cast<float>(low->footprint.minX), static_cast<float>(low->footprint.minZ),
                      static_cast<float>(low->footprint.maxX), static_cast<float>(low->footprint.maxZ)};
        ubo.ground = p.ground;
        ubo.place = {static_cast<float>(p.elevated.groundAt), static_cast<float>(p.elevated.floor),
                     static_cast<float>(p.landmark.scale), 0};
        ubo.draw = {0, batch.cutoff, 1, sun ? 0.0f : 1.0f};
        std::copy(item.materials.begin(), item.materials.begin() + 64, ubo.colors.begin());
        std::copy(item.materials.begin() + 64, item.materials.end(), ubo.emissions.begin());
        item.drawable->mutableUniformBuffers().createOrUpdate(idLandmarkDrawableUBO, &ubo, parameters.context);
    }
    group->render(orchestrator, parameters);
}

void RenderLandmarkLayer::uploadCasts(gfx::UploadPass& uploadPass) {
    if (!castsChanged) return;
    castsChanged = false;
    for (auto& group : castGroups) {
        if (group) group->upload(uploadPass);
    }
    if (lightsGroup) lightsGroup->upload(uploadPass);
}

void RenderLandmarkLayer::drawLights(RenderOrchestrator& orchestrator,
                                     PaintParameters& parameters,
                                     const shading::Mat4& toClip) {
    if (!lightsGroup || lightsGroup->empty() || flavor.night <= 0) return;
    Mat clip;
    std::copy(toClip.begin(), toClip.end(), clip.begin());
    for (const auto& item : items) {
        if (item.kind != DrawItem::Kind::Pool) continue;
        const auto& p = shown[item.placement];
        auto m = anchorMatrix(clip, p.x, p.y, p.z, p.perMetre);
#if !MLN_RENDER_BACKEND_OPENGL
        for (int c = 0; c < 4; c++) m[c * 4 + 2] = (m[c * 4 + 2] + m[c * 4 + 3]) * 0.5f;
#endif
        const auto ubo = light_pools::uniforms(
            m, localMatrix(p.landmark.bearing, p.landmark.scale), static_cast<float>(p.landmark.scale));
        item.drawable->mutableUniformBuffers().createOrUpdate(idLightPoolUBO, &ubo, parameters.context);
    }
    lightsGroup->render(orchestrator, parameters);
}

void RenderLandmarkLayer::receive(gfx::Context& context, const RenderShading& shading) {
    if (!layerGroup || !draws()) return;
    if (const auto* light = shading.getSunLight()) sunLight = light->light;
    if (const auto* uv = shading.getLightsUV()) lightsUV = *uv;
    shadingUBO = shading.getUniformBuffer(true);
    layerGroup->mutableUniformBuffers().set(idLandmarkShadingUBO, shadingUBO);
    const auto& sun = shading.getSunTexture();
    const auto& lights = shading.getLightsTexture();
    for (const auto& item : items) {
        if (item.kind != DrawItem::Kind::Main) continue;
        item.drawable->setTexture(sun, idLandmarkSunShadowTexture);
        item.drawable->setTexture(lights, idLandmarkLightsTexture);
    }
    // The sun's and the lamplight's matrices are per placement, and known only now.
    writeDrawables(context);
}

} // namespace mln
