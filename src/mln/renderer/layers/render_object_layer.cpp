#include <mln/renderer/layers/render_object_layer.hpp>

#include <mln/decks/deck_surface_index.hpp>
#include <mln/decks/deck_tile_cover.hpp>
#include <mln/landmarks/landmarks.hpp>
#include <mln/gfx/context.hpp>
#include <mln/gfx/cull_face_mode.hpp>
#include <mln/gfx/drawable_builder.hpp>
#include <mln/gfx/index_vector.hpp>
#include <mln/gfx/shader_registry.hpp>
#include <mln/gfx/texture2d.hpp>
#include <mln/gfx/vertex_attribute.hpp>
#include <mln/gfx/vertex_vector.hpp>
#include <mln/map/transform_state.hpp>
#include <mln/objects/palette.hpp>
#include <mln/renderer/buckets/fill_extrusion_bucket.hpp>
#include <mln/renderer/buckets/object_bucket.hpp>
#include <mln/renderer/layer_group.hpp>
#include <mln/renderer/light_pools.hpp>
#include <mln/renderer/paint_parameters.hpp>
#include <mln/renderer/render_terrain.hpp>
#include <mln/renderer/render_tile.hpp>
#include <mln/renderer/terrain_elevation_index.hpp>
#include <mln/renderer/update_parameters.hpp>
#include <mln/shaders/object_layer_ubo.hpp>
#include <mln/shaders/segment.hpp>
#include <mln/actor/scheduler.hpp>
#include <mln/util/constants.hpp>
#include <mln/util/containers.hpp>
#include <mln/util/convert.hpp>
#include <mln/util/hash.hpp>
#include <mln/util/mat4.hpp>
#include <mln/util/projection.hpp>

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <numbers>
#include <set>
#include <thread>
#include <unordered_map>

namespace mln {

using namespace shaders;

namespace {

constexpr double pi = std::numbers::pi;
/// Ground pixels from the centre past which an object takes its far model, and the zoom below which all do.
/// At RenderQuality::High; Balanced draws the near models out to 500 px, Battery only the far ones.
constexpr double nearPixels = 850;
double nearPixelsAt(RenderQuality quality) {
    return quality == RenderQuality::High ? nearPixels : quality == RenderQuality::Balanced ? 500 : 0;
}
constexpr double farBelowZoom = 17;
/// Least room under a deck, in metres, for an object that keeps clear of decks.
constexpr double deckClearance = 3;
/// How many models gone from view keep their drawables, and for how long
constexpr std::size_t maxIdleModels = 24;
constexpr auto idleModelLife = std::chrono::seconds(10);
/// A birth for anything already whole, and a death for anything staying: finite, since GPUs disagree on infinities.
constexpr float longAgo = -1e6f;
constexpr float never = 1e6f;
constexpr float ambient = 0.58f;

/// Models that are lamps at night (the web's `LAMPS`): metres their pool reaches, its linear colour, the share of the
/// model's height the head hangs at and the metres its glow reaches; and the glow's strength against the pool.
struct Lamp {
    double reach;
    std::array<double, 3> color;
    double head;
    double glow;
};
const Lamp* lampOf(std::string_view model) {
    static const Lamp streetLamp{.reach = 12, .color = {0.5, 0.36, 0.19}, .head = 0.93, .glow = 0.9};
    return model == "street-lamp" ? &streetLamp : nullptr;
}
constexpr double lampGlow = 0.6;

struct ObjectVertex {
    std::array<float, 3> position;
    std::array<float, 3> normal;
};

struct ObjectInstanceVertex {
    std::array<float, 3> offset;
    std::array<float, 4> shape;
    std::array<float, 2> look;
    std::array<float, 2> slope;
    std::array<float, 2> life;
};
static_assert(sizeof(ObjectInstanceVertex) == 13 * 4);

/// Mercator units per CSS pixel at a zoom: MapLibre's 512 px tile grid.
double mercatorPerPixel(double zoom) {
    return 1 / (512 * std::pow(2.0, zoom));
}

/// Mercator units a metre at a latitude, on the sphere the renderer projects heights onto.
double perMetreAt(double latitude) {
    return 1 / (util::M2PI * util::EARTH_RADIUS_M * std::cos(latitude * pi / 180));
}

std::array<double, 2> mercator(double lng, double lat) {
    return {(180 + lng) / 360, (180 - (180 / pi) * std::log(std::tan(pi / 4 + (lat * pi) / 360))) / 360};
}

std::array<double, 2> unproject(double x, double y) {
    return {x * 360 - 180, (360 / pi) * std::atan(std::exp((1 - 2 * y) * pi)) - 90};
}

struct Plane {
    double elevation, gx, gy;
};

/// The ground under a long object as a plane through its ends (the web's `groundPlane`).
template <typename Sample>
Plane groundPlane(double heading, double along, double across, const Sample& sample) {
    const double c = std::cos(heading), s = std::sin(heading);
    const double a = along / 2;
    const double start = sample(-c * a, -s * a);
    const double end = sample(c * a, s * a);
    const double rise = along > 0 ? (end - start) / along : 0;
    if (!(across > 0)) return {(start + end) / 2, rise * c, rise * s};
    const double b = across / 2;
    const double left = sample(s * b, -c * b);
    const double right = sample(-s * b, c * b);
    const double tilt = (right - left) / across;
    return {(start + end + left + right) / 4, rise * c - tilt * s, rise * s + tilt * c};
}

const style::ObjectLayer::Impl& objectImpl(const Immutable<style::Layer::Impl>& impl) {
    return static_cast<const style::ObjectLayer::Impl&>(*impl);
}

uint64_t mixHash(uint64_t h) {
    h ^= h >> 33;
    h *= 0xff51afd7ed558ccdULL;
    h ^= h >> 33;
    h *= 0xc4ceb9fe1a85ec53ULL;
    h ^= h >> 33;
    return h;
}

/// Shared single-thread delayed wake for render threads without a RunLoop (Android RenderThread).
class OffLoopWakeQueue {
public:
    void schedule(const void* owner, Duration delay, std::weak_ptr<int> alive, std::function<void()> wake) {
        {
            std::scoped_lock lock(mutex);
            if (!started) {
                started = true;
                std::thread([this] { run(); }).detach();
            }
            const auto due = Clock::now() + delay;
            for (auto& entry : pending) {
                if (entry.owner == owner) {
                    entry.due = due;
                    entry.alive = std::move(alive);
                    entry.wake = std::move(wake);
                    cv.notify_one();
                    return;
                }
            }
            pending.push_back({owner, due, std::move(alive), std::move(wake)});
        }
        cv.notify_one();
    }

    void cancel(const void* owner) {
        std::unique_lock lock(mutex);
        std::erase_if(pending, [owner](const Entry& e) { return e.owner == owner; });
        doneCv.wait(lock, [this, owner] { return inFlightOwner != owner; });
    }

private:
    struct Entry {
        const void* owner;
        TimePoint due;
        std::weak_ptr<int> alive;
        std::function<void()> wake;
    };

    void run() {
        std::unique_lock lock(mutex);
        for (;;) {
            if (pending.empty()) {
                cv.wait(lock, [this] { return !pending.empty(); });
            }
            auto nextIt = std::min_element(
                pending.begin(), pending.end(), [](const Entry& a, const Entry& b) { return a.due < b.due; });
            const auto due = nextIt->due;
            if (cv.wait_until(lock, due) == std::cv_status::timeout) {
                const auto now = Clock::now();
                std::vector<Entry> ready;
                for (auto it = pending.begin(); it != pending.end();) {
                    if (it->due <= now) {
                        ready.push_back(std::move(*it));
                        it = pending.erase(it);
                    } else {
                        ++it;
                    }
                }
                for (auto& entry : ready) {
                    inFlightOwner = entry.owner;
                    lock.unlock();
                    if (entry.alive.lock() && entry.wake) entry.wake();
                    lock.lock();
                    inFlightOwner = nullptr;
                    doneCv.notify_all();
                }
            }
        }
    }

    std::mutex mutex;
    std::condition_variable cv;
    std::condition_variable doneCv;
    std::vector<Entry> pending;
    const void* inFlightOwner = nullptr;
    bool started = false;
};

OffLoopWakeQueue& offLoopWakes() {
    static auto* queue = new OffLoopWakeQueue();
    return *queue;
}

bool roleNeedsSeasonalCutout(const objects::SeasonRamps& seasons, const std::string& role, double year) {
    if (seasons.rowOf(role) < 0) return false;
    constexpr double phaseSpread = 13.0 / 365.0;
    for (int s = -2; s <= 2; s++) {
        if (seasons.at(role, objects::plantYear(year, s * 0.5 * phaseSpread)).second < 0.999) return true;
    }
    return false;
}

} // namespace

RenderObjectLayer::RenderObjectLayer(Immutable<style::ObjectLayer::Impl> impl_)
    : RenderLayer(makeMutable<style::ObjectLayerProperties>(std::move(impl_))) {}

RenderObjectLayer::~RenderObjectLayer() {
    cancelLeaveWake();
}

void RenderObjectLayer::scheduleLeaveWake(double delaySeconds) {
    if (!invalidate) return;
    const auto delay = std::chrono::duration_cast<Duration>(
        std::chrono::duration<double>(std::max(delaySeconds, 0.01)));
#if !defined(__ANDROID__)
    // Android's render thread has no RunLoop to time on (3b6ccc68a15); elsewhere the timer fires on this thread.
    if (Scheduler::GetCurrent(false)) {
        if (!leaveTimer) leaveTimer.emplace();
        leaveTimer->start(delay, Duration::zero(), [token = std::weak_ptr<int>(alive), wake = invalidate] {
            if (token.lock() && wake) wake();
        });
        return;
    }
#endif
    offLoopWakes().schedule(this, delay, alive, invalidate);
}

void RenderObjectLayer::cancelLeaveWake() {
    scheduledLeaveWake = -1;
#if !defined(__ANDROID__)
    if (leaveTimer) leaveTimer->stop();
#endif
    offLoopWakes().cancel(this);
}

const style::ObjectLayer::Impl& RenderObjectLayer::impl() const {
    return objectImpl(baseImpl);
}

void RenderObjectLayer::evaluate(const PropertyEvaluationParameters&) {
    passes = RenderPass::Translucent;
    auto properties = makeMutable<style::ObjectLayerProperties>(
        staticImmutableCast<style::ObjectLayer::Impl>(baseImpl));
    properties->renderPasses = mln::underlying_type(passes);
    evaluatedProperties = std::move(properties);
}

void RenderObjectLayer::layerChanged(const TransitionParameters& parameters,
                                     const Immutable<style::Layer::Impl>& newLayer,
                                     UniqueChangeRequestVec& changes) {
    RenderLayer::layerChanged(parameters, newLayer, changes);
    stale = true;
}

std::size_t RenderObjectLayer::removeAllDrawables() {
    modelDraws.clear();
    flutterParts.clear();
    flutterPlaces.clear();
    batches.clear();
    arrangedZoom = -1;
    for (std::size_t pass = 0; pass < 2; pass++) {
        if (castGroups[pass]) castGroups[pass]->clearDrawables();
        castHeights[pass].clear();
    }
    if (lightsGroup) lightsGroup->clearDrawables();
    pools = glows = nullptr;
    return RenderLayer::removeAllDrawables();
}

std::map<std::string, std::size_t> RenderObjectLayer::drawnCounts() const {
    std::map<std::string, std::size_t> out;
    for (const auto& batch : batches) out[batch.model] += batch.count;
    return out;
}

const std::vector<RenderObjectLayer::Primitive>& RenderObjectLayer::primitivesOf(gfx::Context&,
                                                                                 const std::string& name) {
    if (const auto it = primitives.find(name); it != primitives.end()) return it->second;
    std::vector<Primitive> out;
    if (const auto* model = library->find(name)) {
        for (const auto& p : model->glb.primitives) {
            const std::size_t count = p.position.size() / 3;
            if (count == 0 || count > 65536 || p.index.empty()) {
                out.emplace_back();
                continue;
            }
            auto vertices = std::make_shared<gfx::VertexVector<ObjectVertex>>();
            vertices->reserve(count);
            for (std::size_t i = 0; i < count; i++) {
                vertices->emplace_back(ObjectVertex{{p.position[i * 3], p.position[i * 3 + 1], p.position[i * 3 + 2]},
                                                    {p.normal[i * 3], p.normal[i * 3 + 1], p.normal[i * 3 + 2]}});
            }
            std::vector<uint16_t> indices;
            indices.reserve(p.index.size());
            for (const auto i : p.index) indices.push_back(static_cast<uint16_t>(i));
            out.push_back({.vertices = std::move(vertices),
                           .indices = std::make_shared<gfx::IndexVectorBase>(std::move(indices)),
                           .vertexCount = count,
                           .indexCount = p.index.size()});
        }
    }
    return primitives.emplace(name, std::move(out)).first->second;
}

objects::Gather RenderObjectLayer::makeGather(const TransformState& state) {
    const auto& scene = *impl().scene;
    std::string drawnTiles;
    for (const auto& [source, sourceKey] : scene.keys) drawnTiles += "#" + sourceKey;
    if (!featureCache || featureCache->tiles != drawnTiles) {
        auto previousCache = std::move(featureCache);
        if (previousCache) previousCache->previous.reset();
        featureCache = std::make_shared<objects::FeatureCache>();
        featureCache->tiles = std::move(drawnTiles);
        featureCache->previous = std::move(previousCache);
    }
    return {.tiles = scene.tiles, .view = viewOf(state), .cache = featureCache, .read = nullptr};
}

bool RenderObjectLayer::place(const TransformState& state, const PaintParameters& paint, bool regather) {
    // While the map moves the gather runs on a worker, and the objects are placed again when it answers.
    if (regather && continuous) {
        constexpr double movingGatherInterval = 1.0;
        const double nowSec = clock();
        if (gathering) {
            gatherAgain = true;
        } else if (cameraMovingFrame && gathered && nowSec - lastGatherStartSec < movingGatherInterval) {
            gatherDeferred = true;
            if (invalidate) invalidate();
        } else {
            gatherDeferred = false;
            lastGatherStartSec = nowSec;
            gatherInBackground(makeGather(state));
        }
        if (!gatheredUnplaced) return false;
        regather = false;
    }
    gatheredUnplaced = false;
    // The last gather's, kept while the plants it lost are carried over
    auto previous = std::move(placed);
    const auto previousBuckets = std::move(placedBuckets);
    const auto previousGathered = std::move(placedGathered);
    const auto previousLeaving = std::move(leavingPlacements);
    placed.clear();
    placedBuckets.clear();
    placedGathered.reset();
    leavingPlacements.clear();
    const auto& specs = objects::objectSpecs();
    if (births.size() != specs.size()) births.assign(specs.size(), {});
    std::set<std::size_t> outOfRange;
    const double now = clock();
    for (std::size_t s = 0; s < specs.size(); s++) {
        if (!specs[s].grows) continue;
        if (state.getZoom() < specs[s].minzoom) {
            // Out of its range every plant has gone, so each grows in again on the way back
            births[s].clear();
            outOfRange.insert(s);
        } else {
            births[s].begin(now);
        }
    }
    const auto& scene = *impl().scene;
    if (regather) {
        const auto gather = makeGather(state);
        gathered = std::make_shared<const std::vector<objects::Placement>>(
            objects::gatherSpecs(gather, memory, [&](const std::string& name) { return library->has(name); }));
        featureCache->previous.reset();
    }
    placedGathered = gathered;
    std::size_t estimate = placedGathered ? placedGathered->size() : 0;
    for (const auto& [source, sourceBuckets] : scene.buckets) {
        for (const auto& bucket : sourceBuckets) estimate += bucket->placements.size();
    }
    placed.reserve(estimate);
    const auto standOne = [&](const objects::Placement& placement) {
        const auto& instance = placement.instance;
        const auto [x, y] = mercator(instance.lng, instance.lat);
        Placed p{.placement = &placement,
                 .x = x,
                 .y = y,
                 .z = 0,
                 .perMetre = perMetreAt(instance.lat),
                 .gx = 0,
                 .gy = 0,
                 .raised = 0,
                 .key = std::nullopt,
                 .born = std::nullopt,
                 .died = std::nullopt,
                 .missingSince = std::nullopt};
        if (!stand(p, paint)) return;
        if (specs[placement.spec].grows) {
            p.key = std::llround(x * objects::keyCells) * static_cast<int64_t>(objects::keyCells) +
                    std::llround(y * objects::keyCells);
        }
        placed.push_back(p);
    };
    for (const auto& [source, tiles] : scene.tiles) {
        mln::unordered_map<std::string_view, CanonicalTileID> readFrom;
        const auto& sourceBuckets = scene.buckets.at(source);
        for (std::size_t t = 0; t < tiles.size(); t++) {
            placedBuckets.push_back(sourceBuckets[t]);
            for (const auto& placement : sourceBuckets[t]->placements) {
                if (!placement.key.empty()) {
                    const auto [at, first] = readFrom.try_emplace(placement.key, tiles[t].id);
                    if (!first && at->second != tiles[t].id) continue;
                }
                standOne(placement);
            }
        }
    }
    if (placedGathered) {
        for (const auto& placement : *placedGathered) standOne(placement);
    }
    birth(state);
    leave(previous, outOfRange, viewOf(state));
    return true;
}

bool RenderObjectLayer::stand(Placed& p, const PaintParameters& paint) const {
    const auto& specs = objects::objectSpecs();
    const auto& placement = *p.placement;
    const auto& instance = placement.instance;
    const double x = p.x, y = p.y;
    p.z = 0;
    p.gx = 0;
    p.gy = 0;
    p.raised = 0;
    p.terrainSampleKey = 0;
    const auto* lawns = paint.landmarkGround && !paint.landmarkGround->entries.empty() ? paint.landmarkGround : nullptr;
    const auto* deckIndex = paint.deckSurfaces ? paint.deckSurfaces->get() : nullptr;
    const auto* terrain = paint.terrain;
    const auto index = terrain ? terrain->getElevationIndex() : nullptr;
    const auto heightAt = [&](double lng, double lat) -> double {
        const LatLng at{lat, lng};
        if (index) {
            if (const auto h = index->getElevation(at)) return *h;
        }
        if (terrain) {
            if (const auto h = terrain->getElevationForLatLng(at)) return *h;
        }
        return 0;
    };
    const auto meets = terrain && specs[placement.spec].deck ? specs[placement.spec].deck(instance)
                                                             : objects::DeckMeeting::None;
    if (meets == objects::DeckMeeting::Clear && deckIndex) {
        // A span is tested at both ends as well as its middle: one lying beside a deck can reach under it
        const double half = instance.length.value_or(0) / 2 * p.perMetre;
        const double dx = std::cos(instance.heading) * half;
        const double dy = std::sin(instance.heading) * half;
        const bool close = std::ranges::any_of(
            std::array<std::array<double, 2>, 3>{{{0, 0}, {dx, dy}, {-dx, -dy}}}, [&](const auto& end) {
                const auto [lng, lat] = unproject(x + end[0], y + end[1]);
                const auto over = deckIndex->surfaceAt(lng, lat);
                return over && *over - heightAt(lng, lat) < deckClearance;
            });
        if (close) return false;
    }
    const bool onDeck = deckIndex &&
                        (meets == objects::DeckMeeting::Along || meets == objects::DeckMeeting::Point);
    const auto along = meets == objects::DeckMeeting::Along
                           ? std::optional<std::array<double, 2>>{{std::cos(instance.heading),
                                                                   std::sin(instance.heading)}}
                           : std::nullopt;
    const auto deckAt = [&](double lng, double lat) -> std::optional<double> {
        return onDeck ? deckIndex->standOn(lng, lat, along) : std::nullopt;
    };
    if (terrain && instance.conform && instance.length) {
        int on = 0;
        int off = 0;
        bool high = false;
        const auto ground = [&](double east, double south) {
            const auto [lng, lat] = unproject(x + east * p.perMetre, y + south * p.perMetre);
            return heightAt(lng, lat);
        };
        const auto decked = groundPlane(
            instance.heading, *instance.length, instance.conformAcross, [&](double east, double south) {
                const auto [lng, lat] = unproject(x + east * p.perMetre, y + south * p.perMetre);
                const auto deck = deckAt(lng, lat);
                if (!deck) {
                    off++;
                    return heightAt(lng, lat);
                }
                on++;
                high = high || *deck - heightAt(lng, lat) > deckClearance;
                return *deck;
            });
        // Half on a deck high over the ground is a span running in under it, not along it
        const auto plane = on && off && high
                               ? groundPlane(instance.heading, *instance.length, instance.conformAcross, ground)
                               : decked;
        p.z = plane.elevation * p.perMetre;
        p.gx = plane.gx;
        p.gy = plane.gy;
    } else if (const auto lifted = !instance.length && lawns ? lawns->standOn(instance.lng, instance.lat)
                                                             : std::nullopt) {
        // On a landmark's lawn: a park built over the water has only the river under it in the terrain
        p.raised = *lifted - (terrain ? heightAt(instance.lng, instance.lat) : 0);
        p.z = *lifted * p.perMetre;
    } else if (terrain) {
        const auto deck = deckAt(instance.lng, instance.lat);
        if (deck) p.raised = *deck - heightAt(instance.lng, instance.lat);
        p.z = deck.value_or(heightAt(instance.lng, instance.lat)) * p.perMetre;
    }
    if (instance.rise != 0 && instance.length) {
        const double run = instance.rise / *instance.length;
        p.gx += run * std::cos(instance.heading);
        p.gy += run * std::sin(instance.heading);
    }
    if (terrain && index) {
        if (instance.conform && instance.length) {
            const double half = std::max(*instance.length, instance.conformAcross) * 0.5 * p.perMetre;
            p.terrainSampleKey = index->elevationKeyForBox({p.x - half, p.y - half}, {p.x + half, p.y + half});
        } else if (!instance.length || meets != objects::DeckMeeting::Clear) {
            p.terrainSampleKey = index->elevationKeyAt({instance.lat, instance.lng});
        } else {
            const double half = (*instance.length * 0.5) * p.perMetre;
            p.terrainSampleKey = index->elevationKeyForBox({p.x - half, p.y - half}, {p.x + half, p.y + half});
        }
    }
    return true;
}

void RenderObjectLayer::gatherInBackground(objects::Gather gather) {
    if (gathering) {
        gatherAgain = true;
        return;
    }
    gathering = true;
    struct Job {
        objects::Gather gather;
        objects::GatherMemory memory;
        std::vector<objects::Placement> placements;
    };
    auto job = std::make_shared<Job>(Job{.gather = std::move(gather), .memory = std::move(memory), .placements = {}});
    const std::weak_ptr<int> layer = alive;
    Scheduler::GetBackground()->scheduleAndReplyValue(
        util::SimpleIdentity::Empty,
        [job, models = library]() {
            job->placements = objects::gatherSpecs(
                job->gather, job->memory, [&](const std::string& name) { return models->has(name); });
            if (job->gather.cache) job->gather.cache->previous.reset();
            return job;
        },
        [this, layer](const std::shared_ptr<Job>& done) {
            if (!layer.lock()) return;
            memory = std::move(done->memory);
            gathered = std::make_shared<const std::vector<objects::Placement>>(std::move(done->placements));
            gatheredUnplaced = true;
            gathering = false;
            // Placed again with what the gather found; one asked for meanwhile runs from there
            placedKey.clear();
            if (gatherAgain) {
                gatherAgain = false;
                gatheredKey.clear();
            }
            if (invalidate) invalidate();
        });
}

RenderObjectLayer::RestandResult RenderObjectLayer::restand(const PaintParameters& paint) {
    const auto index = paint.terrain ? paint.terrain->getElevationIndex() : nullptr;
    const auto& specs = objects::objectSpecs();
    bool moved = false;
    for (auto& p : placed) {
        if (index && p.terrainSampleKey != 0) {
            const auto& instance = p.placement->instance;
            uint64_t currentKey = 0;
            if (instance.conform && instance.length) {
                const double half = std::max(*instance.length, instance.conformAcross) * 0.5 * p.perMetre;
                currentKey = index->elevationKeyForBox({p.x - half, p.y - half}, {p.x + half, p.y + half});
            } else if (!instance.length || !specs[p.placement->spec].deck ||
                       specs[p.placement->spec].deck(instance) != objects::DeckMeeting::Clear) {
                currentKey = index->elevationKeyAt({instance.lat, instance.lng});
            } else {
                const double half = (*instance.length * 0.5) * p.perMetre;
                currentKey = index->elevationKeyForBox({p.x - half, p.y - half}, {p.x + half, p.y + half});
            }
            if (currentKey == p.terrainSampleKey) {
                continue;
            }
        }
        const double oldZ = p.z, oldGx = p.gx, oldGy = p.gy, oldRaised = p.raised;
        if (!stand(p, paint)) return RestandResult::Rejected;
        if (std::abs(p.z - oldZ) > 0.05 * p.perMetre || std::abs(p.gx - oldGx) > 1e-3 ||
            std::abs(p.gy - oldGy) > 1e-3 || std::abs(p.raised - oldRaised) > 0.05) {
            moved = true;
        }
    }
    return moved ? RestandResult::Moved : RestandResult::Unchanged;
}

double RenderObjectLayer::clock() const {
    return std::chrono::duration<double>(Clock::now() - epoch).count();
}

void RenderObjectLayer::birth(const TransformState& state) {
    const double now = clock();
    const bool still = impl().reducedMotion || !continuous;
    const auto centre = state.getLatLng();
    const auto [cx, cy] = mercator(centre.longitude(), centre.latitude());
    const Size size = state.getSize();
    const double reach = mercatorPerPixel(state.getZoom()) *
                         std::max(size.width ? size.width : 1000.0, size.height ? size.height : 1000.0) * 0.6;
    for (auto& p : placed) {
        if (!p.key) continue;
        const auto birth = births[p.placement->spec].of(*p.key, [&] {
            const double away = std::min(std::hypot(p.x - cx, p.y - cy) / reach, 1.0);
            return still ? static_cast<double>(longAgo)
                         : now + away * objects::growRippleSeconds + p.placement->instance.tint * 0.08;
        });
        p.born = birth.born;
        if (birth.isNew) growingUntil = std::max(growingUntil, birth.born + objects::growSeconds);
    }
}

void RenderObjectLayer::leave(std::vector<Placed>& previous,
                              const std::set<std::size_t>& outOfRange,
                              const objects::View& view) {
    leaveCheckAt.reset();
    if (impl().reducedMotion || !continuous) return;
    const double now = clock();
    std::vector<std::pair<std::size_t, int64_t>> standing;
    standing.reserve(placed.size());
    for (const auto& p : placed) {
        if (p.key) standing.emplace_back(p.placement->spec, *p.key);
    }
    std::ranges::sort(standing);
    bool lingering = false;
    std::vector<Placed> kept;
    for (auto& p : previous) {
        if (!p.key) continue;
        const std::size_t spec = p.placement->spec;
        if (std::ranges::binary_search(standing, std::make_pair(spec, *p.key))) continue;
        // One off screen is simply dropped
        if (view.bounds) {
            const auto [lng, lat] = unproject(p.x, p.y);
            const auto& b = *view.bounds;
            if (lng < b[0] || lng > b[2] || lat < b[1] || lat > b[3]) continue;
        }
        if (!p.died) {
            if (!p.missingSince) p.missingSince = now;
            // It lingers a moment while in view, in case a tile swap brings it straight back
            if (!outOfRange.contains(spec) && now - *p.missingSince < objects::graceSeconds) {
                kept.push_back(p);
                lingering = true;
                continue;
            }
            p.died = now;
            births[spec].leave(*p.key, now);
        }
        if (now - *p.died >= objects::growSeconds) continue;
        kept.push_back(p);
        growingUntil = std::max(growingUntil, *p.died + objects::growSeconds);
    }
    // Look again once the lingering ones have waited long enough, or once the leaving ones are gone
    if (!kept.empty()) leaveCheckAt = now + (lingering ? objects::graceSeconds : objects::growSeconds) + 0.05;
    for (auto& p : kept) {
        p.placement = &leavingPlacements.emplace_back(*p.placement);
        placed.push_back(p);
    }
}

objects::View RenderObjectLayer::viewOf(const TransformState& state) const {
    objects::View view;
    view.zoom = state.getZoom();
    const auto centre = state.getLatLng();
    view.center = {centre.longitude(), centre.latitude()};
    const Size size = state.getSize();
    const double pitch = state.getPitch();
    const double focal = state.getCameraToCenterDistance();
    // GL JS's `getBounds`: the screen's corners, the top clamped to its horizon.
    const double horizon = std::tan(pi / 2 - pitch) * focal * 0.85;
    const double top = std::clamp(size.height / 2.0 - horizon, 0.0, static_cast<double>(size.height));
    std::array<double, 4> bounds{180, 90, -180, -90};
    for (const auto& [x, y] : std::array<std::array<double, 2>, 4>{{{0, top},
                                                                    {double(size.width), top},
                                                                    {double(size.width), double(size.height)},
                                                                    {0, double(size.height)}}}) {
        const auto at = state.screenCoordinateToLatLng({x, y});
        bounds = {std::min(bounds[0], at.longitude()),
                  std::min(bounds[1], at.latitude()),
                  std::max(bounds[2], at.longitude()),
                  std::max(bounds[3], at.latitude())};
    }
    if (size.width > 0 && size.height > 0) view.bounds = bounds;
    // The web's `plantingCamera`.
    const double reach = focal / (512 * std::pow(2.0, view.zoom));
    const double bearing = -state.getBearing();
    const double back = reach * std::sin(pitch);
    const double width = size.width ? size.width : 800, height = size.height ? size.height : 800;
    view.camera = {.x = objects::mercX(view.center[0]) - back * std::sin(bearing),
                   .y = objects::mercY(view.center[1]) + back * std::cos(bearing),
                   .altitude = reach * std::cos(pitch),
                   .focal = focal,
                   .spacing = std::max(5.0, std::sqrt((width * height) / 9000))};
    return view;
}

void RenderObjectLayer::publish() {
    auto& scene = *impl().scene;
    const auto role = impl().role;
    std::vector<std::pair<CanonicalTileID, std::shared_ptr<const ObjectBucket>>> ordered(buckets.begin(),
                                                                                         buckets.end());
    const auto zoomOf = [&](const CanonicalTileID& id) {
        const auto it = readZoom.find(id);
        return it == readZoom.end() ? id.z : it->second;
    };
    std::ranges::sort(ordered, [&](const auto& a, const auto& b) {
        return objects::webTileOrder(zoomOf(a.first), a.first, zoomOf(b.first), b.first);
    });
    auto& tiles = scene.tiles[role];
    auto& held = scene.buckets[role];
    tiles.clear();
    held.clear();
    std::string key;
    for (const auto& [id, bucket] : ordered) {
        tiles.push_back({id, zoomOf(id), bucket->data});
        held.push_back(bucket);
        key += util::toString(zoomOf(id)) + "/" + util::toString(id.z) + "/" + util::toString(id.x) + "/" +
               util::toString(id.y) + ":" + std::to_string(reinterpret_cast<uintptr_t>(bucket.get())) + "|";
    }
    scene.keys[role] = std::move(key);
}

void RenderObjectLayer::arrange(gfx::Context& context, const TransformState& state, bool rebuild) {
    castsChanged = true;
    const auto& options = impl();
    const bool ghost = options.opacity < 1;
    const auto flavor = options.dark ? objects::ObjectFlavor::Dark : objects::ObjectFlavor::Light;
    const auto& seasons = objects::seasonRamps(flavor, options.seasons);
    const std::string look = std::to_string(reinterpret_cast<uintptr_t>(&seasons)) + "|" + (ghost ? "ghost" : "solid") +
                             "|" + std::to_string(reinterpret_cast<uintptr_t>(library.get()));
    if (rebuild || look != drawnLook) {
        RenderLayer::removeAllDrawables();
        if (lightsGroup) lightsGroup->clearDrawables();
        pools = glows = nullptr;
        modelDraws.clear();
        flutterParts.clear();
        for (std::size_t pass = 0; pass < 2; pass++) {
            if (castGroups[pass]) castGroups[pass]->clearDrawables();
        }
        drawnLook = look;
    }
    batches.clear();
    flutterPlaces.clear();
    if (!lightsGroup)
        lightsGroup = context.createLayerGroup(layerIndex, /*initialCapacity=*/1, getID() + "/lights", false);
    for (std::size_t pass = 0; pass < 2; pass++) {
        if (!castGroups[pass]) {
            castGroups[pass] = context.createLayerGroup(layerIndex, /*initialCapacity=*/64, getID() + "/cast", false);
        }
        castHeights[pass].clear();
    }
    const double zoom = state.getZoom();
    arrangedZoom = zoom;
    const double clockNow = clock();
    std::erase_if(placed, [&](const Placed& p) { return p.died && clockNow - *p.died >= objects::growSeconds; });
    const auto centre = state.getLatLng();
    origin = mercator(centre.longitude(), centre.latitude());
    const double nearLimit = nearPixelsAt(quality) * mercatorPerPixel(zoom);
    const double nearSquared = zoom < farBelowZoom ? 0 : nearLimit * nearLimit;
    const auto& specs = objects::objectSpecs();
    const double year = options.seasons ? options.year : objects::midsummer;

    // Quantized padded view box so off-screen tiles are culled without churning shadow casts on small pans.
    bool cullByView = false;
    double cullMinX = 0, cullMaxX = 1, cullMinY = 0, cullMaxY = 1;
    if (const auto view = viewOf(state); view.bounds) {
        const auto& b = *view.bounds;
        const double pad = std::max(std::max(b[2] - b[0], b[3] - b[1]) * 0.25, 0.001);
        if (b[0] <= b[2] && b[0] - pad > -180.0 && b[2] + pad < 180.0) {
            const auto nw = mercator(b[0], std::min(b[3], 85.0));
            const auto se = mercator(b[2], std::max(b[1], -85.0));
            const double span = std::max(se[0] - nw[0], se[1] - nw[1]);
            const double cell = std::max(span * 0.25, 1e-6);
            cullMinX = std::floor((nw[0] - cell) / cell) * cell;
            cullMaxX = std::ceil((se[0] + cell) / cell) * cell;
            cullMinY = std::floor((nw[1] - cell) / cell) * cell;
            cullMaxY = std::ceil((se[1] + cell) / cell) * cell;
            cullByView = true;
        }
    }

    // In range, in the quantized view box, and within each spec's budget of the centre.
    std::vector<std::vector<const Placed*>> bySpec(specs.size());
    for (const auto& p : placed) {
        const auto& spec = specs[p.placement->spec];
        if (zoom < spec.minzoom) continue;
        if (cullByView && (p.x < cullMinX || p.x > cullMaxX || p.y < cullMinY || p.y > cullMaxY)) continue;
        bySpec[p.placement->spec].push_back(&p);
    }
    const double lngScale = std::cos(centre.latitude() * pi / 180);
    mln::unordered_map<std::string, std::vector<const Placed*>> groups;
    mln::unordered_map<std::string_view, std::string> farModelNames;
    const auto add = [&](const std::string& model, const Placed* p, bool near) {
        if (near) {
            groups[model].push_back(p);
            return;
        }
        auto [it, inserted] = farModelNames.try_emplace(model);
        if (inserted) {
            std::string candidate;
            candidate.reserve(model.size() + objects::farSuffix.size());
            candidate.append(model);
            candidate.append(objects::farSuffix);
            it->second = library->has(candidate) ? std::move(candidate) : model;
        }
        groups[it->second].push_back(p);
    };
    for (std::size_t s = 0; s < specs.size(); s++) {
        auto& list = bySpec[s];
        if (const auto budget = specs[s].budget; budget && specs[s].place && list.size() > *budget) {
            const auto away = [&](const Placed* p) {
                const auto& i = p->placement->instance;
                const double dlng = (i.lng - centre.longitude()) * lngScale;
                const double dlat = i.lat - centre.latitude();
                return dlng * dlng + dlat * dlat;
            };
            std::nth_element(
                list.begin(), list.begin() + static_cast<std::ptrdiff_t>(*budget), list.end(),
                [&](const Placed* a, const Placed* b) { return away(a) < away(b); });
            list.resize(*budget);
        }
        for (const auto* p : list) {
            const auto& instance = p->placement->instance;
            const double dx = p->x - origin[0], dy = p->y - origin[1];
            const bool near = dx * dx + dy * dy <= nearSquared;
            const auto* deciduous = objects::deciduousOf(instance.model);
            if (!deciduous || seasons.rowOf(deciduous->role) < 0) {
                add(instance.model, p, near);
                continue;
            }
            // Branches show under any crown not in full leaf; a crown with none left is not drawn at all.
            const double leaf = seasons
                                    .at(deciduous->role,
                                        objects::plantYear(year, objects::phaseOf(instance.tint, instance.shade)))
                                    .second;
            if (leaf < 0.98) add(deciduous->bare, p, near);
            if (leaf > 0.02) add(instance.model, p, near);
        }
    }

    if (uploadedRamps != &seasons || !ramps) {
        if (!ramps) ramps = context.createTexture2D();
        ramps->setFormat(gfx::TexturePixelType::RGBA, gfx::TextureChannelDataType::Float);
        ramps->upload(seasons.texels.data(),
                      Size{static_cast<uint32_t>(objects::rampSteps),
                           static_cast<uint32_t>(seasons.roles.size() * objects::rampStops)});
        ramps->setSamplerConfiguration({.filter = gfx::TextureFilterType::Nearest,
                                        .wrapU = gfx::TextureWrapType::Clamp,
                                        .wrapV = gfx::TextureWrapType::Clamp});
        uploadedRamps = &seasons;
    }

    // Models gone from view keep their drawables a while, switched off, so one coming back (a near model swapping with
    // its far variant as the camera moves) builds nothing; the longest idle give them up past a time or a count.
    const auto now = Clock::now();
    std::vector<std::pair<TimePoint, std::string>> idle;
    for (auto& [name, draw] : modelDraws) {
        if (groups.contains(name)) continue;
        if (!draw.idleSince) {
            draw.idleSince = now;
            for (auto* part : draw.parts) part->setEnabled(false);
        }
        idle.emplace_back(*draw.idleSince, name);
    }
    std::ranges::sort(idle, std::greater<>());
    std::optional<mln::unordered_set<const gfx::Drawable*>> dropped;
    for (std::size_t i = 0; i < idle.size(); i++) {
        if (i < maxIdleModels && now - idle[i].first < idleModelLife) continue;
        const auto it = modelDraws.find(idle[i].second);
        if (!dropped) dropped.emplace();
        dropped->insert(it->second.parts.begin(), it->second.parts.end());
        for (const auto& casts : it->second.casts) dropped->insert(casts.begin(), casts.end());
        modelDraws.erase(it);
    }
    if (dropped && !dropped->empty()) {
        const auto isDropped = [&](gfx::Drawable& drawable) {
            return dropped->contains(&drawable);
        };
        static_cast<LayerGroup&>(*layerGroup).removeDrawablesIf(isDropped);
        for (auto& group : castGroups) {
            if (group) static_cast<LayerGroup&>(*group).removeDrawablesIf(isDropped);
        }
        std::erase_if(flutterParts, [&](const FlutterPart& part) { return dropped->contains(part.drawable); });
    }
    for (const auto& [name, draw] : modelDraws) {
        if (!draw.idleSince) continue;
        // Below any height a shadow map draws
        for (std::size_t pass = 0; pass < 2; pass++) {
            for (auto* cast : draw.casts[pass]) castHeights[pass].emplace_back(cast, -1.0);
        }
    }

    std::vector<float> lampPools, lampGlows;
    uint64_t nextCastHash = 0;
    anyGrowingCutout = false;
    for (const auto& [name, list] : groups) {
        const auto* model = library->find(name);
        if (!model) continue;
        // A measured crown is sized against the near model's width even when the far one is drawn.
        const auto canonicalName = objects::nearOf(name);
        const auto* nearModel = library->find(canonicalName);
        const double nearWidth = nearModel && nearModel->width > 0 ? nearModel->width : 1;
        const double length = model->length > 0 ? model->length : 1;
        const uint64_t modelHash = std::hash<std::string_view>{}(canonicalName);

        const auto existing = modelDraws.find(name);
        auto& draw = existing != modelDraws.end() ? existing->second : modelDraws[name];
        if (draw.idleSince) {
            draw.idleSince.reset();
            for (auto* part : draw.parts) part->setEnabled(true);
        }
        if (!draw.instances) draw.instances = std::make_shared<gfx::VertexVector<ObjectInstanceVertex>>();
        auto& instances = static_cast<gfx::VertexVector<ObjectInstanceVertex>&>(*draw.instances);
        const std::size_t drawnCount = instances.elements();
        instances.clear();
        instances.reserve(list.size());
        bool batchGrowing = false;
        for (const auto* p : list) {
            const auto& instance = p->placement->instance;
            const double across = instance.width ? *instance.width / nearWidth : instance.spread;
            if (p->died || (p->born && clockNow - *p->born < objects::growSeconds)) batchGrowing = true;
            // Order-independent hash over canonical model + world pose so near/far swaps & origin rebases keep casts cached.
            const uint64_t ph = mixHash(modelHash ^
                                        mixHash(static_cast<uint64_t>(std::llround(p->x * 1e7))) ^
                                        mixHash(static_cast<uint64_t>(std::llround(p->y * 1e7)) * 0x9e3779b97f4a7c15ULL) ^
                                        mixHash(static_cast<uint64_t>(std::llround(p->z * 1e5)) * 0xbf58476d1ce4e5b9ULL) ^
                                        mixHash(static_cast<uint64_t>(std::llround(instance.height * 100.0)) *
                                                0x94d049bb133111ebULL));
            nextCastHash += ph;
            instances.emplace_back(ObjectInstanceVertex{
                .offset = {static_cast<float>(p->x - origin[0]),
                           static_cast<float>(p->y - origin[1]),
                           static_cast<float>(p->z)},
                .shape = {static_cast<float>(instance.height * p->perMetre),
                          static_cast<float>(across * p->perMetre),
                          static_cast<float>(instance.heading),
                          static_cast<float>(instance.length ? *instance.length / (length * across) : 1.0)},
                .look = {static_cast<float>(instance.shade), static_cast<float>(instance.tint)},
                .slope = {static_cast<float>(p->gx), static_cast<float>(p->gy)},
                .life = {p->born ? static_cast<float>(*p->born) : longAgo,
                         p->died ? static_cast<float>(*p->died) : never},
            });
        }
        instances.updateModified();
        batches.push_back({.model = name, .count = list.size()});
        if (std::ranges::any_of(model->parts, [](const auto& part) { return part.flutter[0] > 0; })) {
            for (const auto* p : list)
                flutterPlaces.emplace_back(p->placement->instance.lat, p->placement->instance.lng);
        }
        if (const auto* lamp = lampOf(canonicalName)) {
            const double perMetre = placed.front().perMetre;
            for (const auto* p : list) {
                const float x = static_cast<float>(p->x - origin[0]), y = static_cast<float>(p->y - origin[1]);
                const double share = light_pools::groundShare(p->raised);
                if (share > 0) {
                    lampPools.insert(lampPools.end(),
                                     {x,
                                      y,
                                      0,
                                      static_cast<float>(lamp->reach * perMetre),
                                      static_cast<float>(lamp->color[0] * share),
                                      static_cast<float>(lamp->color[1] * share),
                                      static_cast<float>(lamp->color[2] * share)});
                }
                const double head = p->z + model->height * lamp->head * p->placement->instance.height * p->perMetre;
                lampGlows.insert(lampGlows.end(),
                                 {x,
                                  y,
                                  static_cast<float>(head),
                                  static_cast<float>(lamp->glow * perMetre),
                                  static_cast<float>(lamp->color[0] * lampGlow),
                                  static_cast<float>(lamp->color[1] * lampGlow),
                                  static_cast<float>(lamp->color[2] * lampGlow)});
            }
        }
        double scale = 0;
        bool stretched = false;
        for (const auto* p : list) {
            scale = std::max(scale, p->placement->instance.height * p->perMetre);
            stretched = stretched || p->placement->instance.length.has_value();
        }
        draw.tallest = scale * model->height;

        if (existing == modelDraws.end()) {
            if (castShader) buildCasts(context, name, stretched, draw);
            buildModel(context, name, draw, ghost, batchGrowing, year, flavor, seasons);
        } else {
            if (drawnCount != list.size()) resize(context, name, draw);
            updatePartShaders(draw, batchGrowing);
        }
        if (batchGrowing) anyGrowingCutout = true;
        for (std::size_t pass = 0; pass < 2; pass++) {
            for (auto* cast : draw.casts[pass]) castHeights[pass].emplace_back(cast, draw.tallest);
        }
    }
    if (rebuild || nextCastHash != lastCastHash) {
        lastCastHash = nextCastHash;
        castVersion++;
    }
    // The lamps' pools and glows keep their drawables too while there are any
    if (pools && !light_pools::refill(*pools, lampPools)) {
        lightsGroup->clearDrawables();
        pools = nullptr;
    }
    if (!pools && lightsGroup) {
        if (auto drawable = light_pools::build(
                context, poolShader, getID() + "/pools", light_pools::instances(lampPools), false)) {
            pools = drawable.get();
            static_cast<LayerGroup&>(*lightsGroup).addDrawable(std::move(drawable));
        }
    }
    if (glows && !light_pools::refill(*glows, lampGlows)) {
        static_cast<LayerGroup&>(*layerGroup).removeDrawablesIf([&](gfx::Drawable& drawable) {
            return &drawable == glows;
        });
        glows = nullptr;
    }
    if (!glows) {
        if (auto drawable = light_pools::build(
                context, poolShader, getID() + "/glows", light_pools::instances(lampGlows), true)) {
            drawable->setDrawPriority(std::numeric_limits<int32_t>::max() / 2);
            drawable->setEnabled(false);
            glows = drawable.get();
            static_cast<LayerGroup&>(*layerGroup).addDrawable(std::move(drawable));
        }
    }
}

void RenderObjectLayer::buildModel(gfx::Context& context,
                                   const std::string& name,
                                   ModelDraw& draw,
                                   bool ghost,
                                   bool batchGrowing,
                                   double year,
                                   objects::ObjectFlavor flavor,
                                   const objects::SeasonRamps& seasons) {
    const auto* model = library->find(name);
    const auto& parts = primitivesOf(context, name);
    const auto count = draw.instances->getRawCount();
    auto& group = static_cast<LayerGroup&>(*layerGroup);
    for (std::size_t k = 0; k < parts.size() && k < model->glb.primitives.size(); k++) {
        const auto& part = parts[k];
        if (!part.vertices) continue;
        const auto& source = model->glb.primitives[k];
        const auto& role = source.material;
        const bool staticCutout = objects::isSheer(role) || roleNeedsSeasonalCutout(seasons, role, year);
        const bool needsCutout = staticCutout || batchGrowing || !opaqueShader;

        auto attributes = context.createVertexAttributeArray();
        if (const auto& attr = attributes->set(idObjectPositionVertexAttribute)) {
            attr->setSharedRawData(part.vertices,
                                   offsetof(ObjectVertex, position),
                                   0,
                                   sizeof(ObjectVertex),
                                   gfx::AttributeDataType::Float3);
        }
        if (const auto& attr = attributes->set(idObjectNormalVertexAttribute)) {
            attr->setSharedRawData(
                part.vertices, offsetof(ObjectVertex, normal), 0, sizeof(ObjectVertex), gfx::AttributeDataType::Float3);
        }
        auto instanceAttributes = context.createVertexAttributeArray();
        const auto share = [&](std::size_t id, std::size_t offset, gfx::AttributeDataType type) {
            if (const auto& attr = instanceAttributes->set(id)) {
                attr->setSharedRawData(
                    draw.instances, static_cast<uint32_t>(offset), 0, sizeof(ObjectInstanceVertex), type);
            }
        };
        share(idObjectOffsetInstanceAttribute, offsetof(ObjectInstanceVertex, offset), gfx::AttributeDataType::Float3);
        share(idObjectShapeInstanceAttribute, offsetof(ObjectInstanceVertex, shape), gfx::AttributeDataType::Float4);
        share(idObjectLookInstanceAttribute, offsetof(ObjectInstanceVertex, look), gfx::AttributeDataType::Float2);
        share(idObjectSlopeInstanceAttribute, offsetof(ObjectInstanceVertex, slope), gfx::AttributeDataType::Float2);
        share(idObjectLifeInstanceAttribute, offsetof(ObjectInstanceVertex, life), gfx::AttributeDataType::Float2);

        auto builder = context.createDrawableBuilder(getID());
        if (!builder) return;
        builder->setShader(needsCutout ? shader : opaqueShader);
        builder->setIs3D(true);
        builder->setRenderPass(RenderPass::Translucent);
        builder->setEnableColor(true);
        builder->setColorMode(ghost ? gfx::ColorMode::alphaBlended() : gfx::ColorMode::unblended());
        // Only a solid may be culled. The map's frame is mirrored against the screen's, so outward faces land
        // clockwise (the web's `FRONT_FACE`).
        builder->setCullFaceMode(model->cullable ? gfx::CullFaceMode{.enabled = true,
                                                                     .side = gfx::CullFaceSideType::Back,
                                                                     .winding = gfx::CullFaceWindingType::Clockwise}
                                                 : gfx::CullFaceMode::disabled());
        builder->setEnableStencil(false);
        builder->setEnableDepth(true);
        builder->setDepthType(ghost ? gfx::DepthMaskType::ReadOnly : gfx::DepthMaskType::ReadWrite);
        builder->setVertexAttributes(std::move(attributes));
        builder->setInstanceAttributes(std::move(instanceAttributes));
        builder->setRawVertices({}, part.vertexCount, gfx::AttributeDataType::Float3);
        const SegmentBase segment{0, 0, part.vertexCount, part.indexCount, 0, count};
        builder->setSegments(gfx::Triangles(), part.indices, &segment, 1);
        builder->setTexture(ramps, idObjectRampsTexture);
        builder->flush(context);

        const auto color = objects::paletteColor(flavor, role)
                               .value_or(objects::RGB{source.color[0], source.color[1], source.color[2]});
        const auto alt = objects::paletteColor(flavor, role + "-alt").value_or(color);
        const auto& extra = model->parts[k];
        const ObjectDrawableUBO ubo{
            .color = {color[0], color[1], color[2], static_cast<float>(seasons.rowOf(role))},
            .color_alt = {alt[0], alt[1], alt[2], objects::isSheer(role) ? 1.0f : 0.0f},
            .crown = {extra.occlusion[0], extra.occlusion[1], extra.occlusion[2], role == "lamp" ? 1.0f : 0.0f},
            .flutter = {0.0f, extra.flutter[1], extra.flutter[2], 0.0f},
        };
        for (auto& drawable : builder->clearDrawables()) {
            auto flutterUbo = ubo;
            if (extra.flutter[0] > 0) {
                flutterUbo.flutter[0] = extra.flutter[0] * flutterGain;
                flutterParts.push_back({.drawable = drawable.get(), .ubo = ubo});
                flutterParts.back().ubo.flutter[0] = extra.flutter[0];
            }
            drawable->mutableUniformBuffers().createOrUpdate(idObjectDrawableUBO, &flutterUbo, context);
            draw.parts.push_back(drawable.get());
            draw.partStaticCutout.push_back(staticCutout);
            draw.partIsCutout.push_back(needsCutout);
            group.addDrawable(std::move(drawable));
            ++stats.drawablesAdded;
        }
    }
}

void RenderObjectLayer::updatePartShaders(ModelDraw& draw, bool batchGrowing) {
    if (!opaqueShader) return;
    for (std::size_t i = 0; i < draw.parts.size() && i < draw.partStaticCutout.size(); i++) {
        const bool needsCutout = draw.partStaticCutout[i] || batchGrowing;
        if (draw.partIsCutout[i] == needsCutout) continue;
        draw.partIsCutout[i] = needsCutout;
        draw.parts[i]->setShader(needsCutout ? shader : opaqueShader);
    }
}

void RenderObjectLayer::resize(gfx::Context& context, const std::string& name, ModelDraw& draw) {
    const auto count = draw.instances->getRawCount();
    const auto redraw = [&](const std::vector<gfx::Drawable*>& drawables, const std::string& modelName) {
        const auto* model = library->find(modelName);
        const auto& parts = primitivesOf(context, modelName);
        std::size_t next = 0;
        for (std::size_t k = 0; k < parts.size() && k < model->glb.primitives.size() && next < drawables.size(); k++) {
            const auto& part = parts[k];
            if (!part.vertices || (&drawables != &draw.parts && objects::isSheer(model->glb.primitives[k].material)))
                continue;
            auto* drawable = drawables[next++];
            const SegmentBase segment{0, 0, part.vertexCount, part.indexCount, 0, count};
            drawable->updateVertexAttributes(
                drawable->getVertexAttributes(), part.vertexCount, gfx::Triangles(), part.indices, &segment, 1);
        }
    };
    redraw(draw.parts, name);
    for (const auto& casts : draw.casts) redraw(casts, draw.castModel);
}

void RenderObjectLayer::buildCasts(gfx::Context& context, const std::string& name, bool stretched, ModelDraw& draw) {
    // Cast with the far variant, since the maps are too coarse to show more; not a stretched batch, whose scale is
    // set by its own model's length.
    const std::string far = name + std::string(objects::farSuffix);
    draw.castModel = !stretched && library->has(far) ? far : name;
    const auto* model = library->find(draw.castModel);
    if (!model) return;
    const auto& parts = primitivesOf(context, draw.castModel);
    const auto& instances = draw.instances;
    for (std::size_t pass = 0; pass < 2; pass++) {
        if (!castGroups[pass]) continue;
        auto& group = static_cast<LayerGroup&>(*castGroups[pass]);
        for (std::size_t k = 0; k < parts.size() && k < model->glb.primitives.size(); k++) {
            const auto& part = parts[k];
            if (!part.vertices || objects::isSheer(model->glb.primitives[k].material)) continue;
            auto attributes = context.createVertexAttributeArray();
            if (const auto& attr = attributes->set(idObjectPositionVertexAttribute)) {
                attr->setSharedRawData(part.vertices,
                                       offsetof(ObjectVertex, position),
                                       0,
                                       sizeof(ObjectVertex),
                                       gfx::AttributeDataType::Float3);
            }
            auto instanceAttributes = context.createVertexAttributeArray();
            const auto share = [&](std::size_t id, std::size_t offset, gfx::AttributeDataType type) {
                if (const auto& attr = instanceAttributes->set(id)) {
                    attr->setSharedRawData(
                        instances, static_cast<uint32_t>(offset), 0, sizeof(ObjectInstanceVertex), type);
                }
            };
            share(idObjectOffsetInstanceAttribute,
                  offsetof(ObjectInstanceVertex, offset),
                  gfx::AttributeDataType::Float3);
            share(
                idObjectShapeInstanceAttribute, offsetof(ObjectInstanceVertex, shape), gfx::AttributeDataType::Float4);
            share(
                idObjectSlopeInstanceAttribute, offsetof(ObjectInstanceVertex, slope), gfx::AttributeDataType::Float2);
            auto builder = context.createDrawableBuilder(getID() + "/cast");
            if (!builder) return;
            builder->setShader(castShader);
            builder->setIs3D(true);
            builder->setRenderPass(RenderPass::Translucent);
            builder->setEnableStencil(false);
            builder->setCullFaceMode(gfx::CullFaceMode::disabled());
            const bool sun = pass == 0;
            builder->setEnableColor(!sun);
            builder->setEnableDepth(sun);
            if (sun) builder->setDepthType(gfx::DepthMaskType::ReadWrite);
            builder->setColorMode(gfx::ColorMode::unblended());
            builder->setVertexAttributes(std::move(attributes));
            builder->setInstanceAttributes(std::move(instanceAttributes));
            builder->setRawVertices({}, part.vertexCount, gfx::AttributeDataType::Float3);
            const SegmentBase segment{0, 0, part.vertexCount, part.indexCount, 0, instances->getRawCount()};
            builder->setSegments(gfx::Triangles(), part.indices, &segment, 1);
            builder->flush(context);
            for (auto& drawable : builder->clearDrawables()) {
                if (sun) {
                    drawable->setDepthBias(gfx::Drawable::DepthBias{.slope = 1.5f, .constant = 2.0f});
                    drawable->setDepthModeOverride(gfx::DepthMode{
                        .func = gfx::DepthFunctionType::Less, .mask = gfx::DepthMaskType::ReadWrite, .range = {0, 1}});
                }
                draw.casts[pass].push_back(drawable.get());
                group.addDrawable(std::move(drawable));
            }
        }
    }
}

void RenderObjectLayer::castKey(std::vector<double>& key) const {
    key.push_back(static_cast<double>(castVersion));
}

void RenderObjectLayer::drawCast(bool sun,
                                 RenderOrchestrator& orchestrator,
                                 PaintParameters& parameters,
                                 const shading::Mat4& toClip,
                                 double least) {
    const std::size_t pass = sun ? 0 : 1;
    auto& group = castGroups[pass];
    if (!group || group->empty()) return;
    mat4 about;
    matrix::identity(about);
    matrix::translate(about, about, origin[0], origin[1], 0);
    mat4 clip;
    std::copy(toClip.begin(), toClip.end(), clip.begin());
    matrix::multiply(clip, clip, about);
    auto m = util::cast<float>(clip);
#if !MLN_RENDER_BACKEND_OPENGL
    // Metal and the others clip z to [0, 1]: the depth the receivers compare is the GL clip z, halved and lifted
    for (int c = 0; c < 4; c++) m[c * 4 + 2] = (m[c * 4 + 2] + m[c * 4 + 3]) * 0.5f;
#endif
    const ObjectCastUBO ubo{.matrix = m};
    group->mutableUniformBuffers().createOrUpdate(idObjectCastUBO, &ubo, parameters.context);
    for (auto& [drawable, tallest] : castHeights[pass]) drawable->setEnabled(tallest >= least);
    group->render(orchestrator, parameters);
}

void RenderObjectLayer::uploadCasts(gfx::UploadPass& uploadPass) {
    if (lightsGroup) lightsGroup->upload(uploadPass);
    // Only an arrangement writes the instances the casts share, or adds casts
    if (!castsChanged) return;
    castsChanged = false;
    // drawCast enables each cast by its height after this upload, and an upload skips a disabled drawable: one left
    // out while another drawable grew their shared instance buffer would draw from the freed buffer
    for (auto& group : castGroups) {
        if (!group) continue;
        static_cast<LayerGroup&>(*group).visitDrawables([](gfx::Drawable& drawable) { drawable.setEnabled(true); });
        group->upload(uploadPass);
    }
}

void RenderObjectLayer::drawLights(RenderOrchestrator& orchestrator,
                                   PaintParameters& parameters,
                                   const shading::Mat4& toClip) {
    if (!pools || !lightsGroup) return;
    mat4 about;
    matrix::identity(about);
    matrix::translate(about, about, origin[0], origin[1], 0);
    mat4 clip;
    std::copy(toClip.begin(), toClip.end(), clip.begin());
    matrix::multiply(clip, clip, about);
    auto m = util::cast<float>(clip);
#if !MLN_RENDER_BACKEND_OPENGL
    for (int c = 0; c < 4; c++) m[c * 4 + 2] = (m[c * 4 + 2] + m[c * 4 + 3]) * 0.5f;
#endif
    const auto ubo = light_pools::uniforms(m, light_pools::identityLocal, 1);
    pools->mutableUniformBuffers().createOrUpdate(idLightPoolUBO, &ubo, parameters.context);
    lightsGroup->render(orchestrator, parameters);
}

void RenderObjectLayer::receive(gfx::Context& context, const RenderShading& shading) {
    if (!layerGroup) return;
    if (const auto* light = shading.getSunLight()) {
        mat4 about;
        matrix::identity(about);
        matrix::translate(about, about, origin[0], origin[1], 0);
        mat4 sun;
        std::copy(light->light.begin(), light->light.end(), sun.begin());
        matrix::multiply(sun, sun, about);
        props.sun_light = util::cast<float>(sun);
    } else {
        mat4 identity;
        matrix::identity(identity);
        props.sun_light = util::cast<float>(identity);
    }
    if (const auto* uv = shading.getLightsUV()) {
        mat4 about;
        matrix::identity(about);
        matrix::translate(about, about, origin[0], origin[1], 0);
        mat4 lights;
        std::copy(uv->begin(), uv->end(), lights.begin());
        matrix::multiply(lights, lights, about);
        props.light_uv = util::cast<float>(lights);
    }
    layerGroup->mutableUniformBuffers().createOrUpdate(idObjectPropsUBO, &props, context);
    layerGroup->mutableUniformBuffers().set(idObjectShadingUBO, shading.getUniformBuffer(true));
    const auto& sunTexture = shading.getSunTexture();
    const auto& lightsTexture = shading.getLightsTexture();
    static_cast<LayerGroup&>(*layerGroup).visitDrawables([&](gfx::Drawable& drawable) {
        if (&drawable == glows) return;
        drawable.setTexture(sunTexture, idObjectSunShadowTexture);
        drawable.setTexture(lightsTexture, idObjectLightsTexture);
    });
    // The glow round each lamp's head, at night and only over solid objects
    if (glows) {
        glows->setEnabled(shading.getLightStrength() > 0 && impl().opacity >= 1);
        const auto ubo = light_pools::uniforms(props.matrix, light_pools::identityLocal, 1, billboard);
        glows->mutableUniformBuffers().createOrUpdate(idLightPoolUBO, &ubo, context);
    }
}

void RenderObjectLayer::updateFlutter(gfx::Context& context, const TransformState& state) {
    const std::array<double, 5> camera{state.getLatLng().latitude(),
                                       state.getLatLng().longitude(),
                                       state.getZoom(),
                                       state.getPitch(),
                                       state.getBearing()};
    const bool moved = lastCamera != camera;
    lastCamera = camera;
    const double now = clock();
    if (impl().reducedMotion || !continuous || flutterPlaces.empty()) {
        flutter.stop();
    } else if (moved) {
        flutter.moved();
    }
    // The web flutters on `idle`: a moving frame asks for one more, still, to see the map has settled.
    if (!flutter.running(now) && flutter.armedToStart() && continuous && !impl().reducedMotion &&
        util::rad2deg(state.getPitch()) >= objects::Flutter::minPitch) {
        const Size size = state.getSize();
        const bool inView = std::ranges::any_of(flutterPlaces, [&](const LatLng& place) {
            const auto point = state.latLngToScreenCoordinate(place);
            return point.x >= 0 && point.y >= 0 && point.x <= size.width && point.y <= size.height;
        });
        if (inView) {
            if (moved) {
                if (invalidate) invalidate();
            } else {
                flutter.settle(now);
            }
        }
    }
    const float gain = flutter.gain(now);
    if (gain != flutterGain) {
        flutterGain = gain;
        for (auto& part : flutterParts) {
            auto ubo = part.ubo;
            ubo.flutter[0] *= gain;
            part.drawable->mutableUniformBuffers().createOrUpdate(idObjectDrawableUBO, &ubo, context);
        }
    }
    if (flutter.running(now) && invalidate) invalidate();
}

void RenderObjectLayer::update(gfx::ShaderRegistry& shaders,
                               gfx::Context& context,
                               const TransformState& state,
                               const std::shared_ptr<UpdateParameters>& parameters,
                               const PaintParameters& paint,
                               const RenderTree&,
                               UniqueChangeRequestVec& changes) {
    // A still image or snapshot shows every plant whole
    continuous = parameters->mode == MapMode::Continuous;
    if (!shader) shader = context.getGenericShader(shaders, "ObjectShader", gfx::ProjectionVariant::Mercator);
    if (!opaqueShader)
        opaqueShader = context.getGenericShader(shaders, "ObjectOpaqueShader", gfx::ProjectionVariant::Mercator);
    if (!castShader)
        castShader = context.getGenericShader(shaders, "ObjectCastShader", gfx::ProjectionVariant::Mercator);
    if (!poolShader)
        poolShader = context.getGenericShader(shaders, "LightPoolShader", gfx::ProjectionVariant::Mercator);
    if (!shader) return;
    if (!layerGroup) {
        auto group = context.createLayerGroup(layerIndex, /*initialCapacity=*/64, getID(), /*renderToTerrain=*/false);
        if (!group) return;
        setLayerGroup(std::move(group), changes);
    }
    const auto& options = impl();
    if (options.models != library) {
        library = options.models;
        primitives.clear();
        stale = true;
    }
    // Objects stand on the Mercator ground; the globe hands over to it well below their zooms.
    if (!library || state.isGlobeRendering()) {
        if (!buckets.empty() || !batches.empty()) {
            buckets.clear();
            placed.clear();
            removeAllDrawables();
        }
        return;
    }

    // The tiles drawn: each unless all its area is drawn by its children.
    std::map<CanonicalTileID, std::shared_ptr<const ObjectBucket>> present;
    std::set<CanonicalTileID> held;
    readZoom.clear();
    if (renderTiles) {
        for (const RenderTile& tile : *renderTiles) {
            const auto& canonical = tile.getOverscaledTileID().canonical;
            held.insert(canonical);
            if (const auto* data = tile.getLayerRenderData(*baseImpl); data && data->bucket) {
                present[canonical] = std::static_pointer_cast<const ObjectBucket>(data->bucket);
                const auto z = tile.getOverscaledTileID().overscaledZ;
                const auto [it, added] = readZoom.try_emplace(canonical, z);
                if (!added) it->second = std::min(it->second, z);
            }
        }
    }
    const decks::HeldTile isHeld = [&](const CanonicalTileID& id) {
        return held.contains(id);
    };
    std::map<CanonicalTileID, std::shared_ptr<const ObjectBucket>> drawn;
    for (const auto& [id, bucket] : present) {
        if (!decks::childrenDrawn(id, isHeld)) drawn.emplace(id, bucket);
    }

    buckets = std::move(drawn);
    publish();
    if (!options.draws) {
        if (!batches.empty() || !placed.empty()) {
            placed.clear();
            removeAllDrawables();
        }
        return;
    }

    // What is gathered depends on the tiles and the view; where it stands, on the ground, lawns and decks too. A new
    // ground (the drawn terrain changes as the camera moves) stands the same gather again.
    std::string gatherKey;
    for (const auto& [source, sourceKey] : options.scene->keys) gatherKey += "#" + sourceKey;
    // The planted areas follow the view: gathered again once it has moved a quarter of its span or turned.
    {
        const auto view = viewOf(state);
        const double span = view.bounds
                                ? std::max((*view.bounds)[2] - (*view.bounds)[0], (*view.bounds)[3] - (*view.bounds)[1])
                                : 1;
        const double step = std::max(span * 0.25, 1e-9);
        gatherKey += "@" + std::to_string(std::lround(view.zoom * 4)) + "/" +
                     std::to_string(std::lround(view.center[0] / step)) + "/" +
                     std::to_string(std::lround(view.center[1] / step)) + "/" +
                     std::to_string(std::lround(util::rad2deg(state.getPitch()) / 5)) + "/" +
                     std::to_string(std::lround(util::rad2deg(state.getBearing()) / 10)) + "/" +
                     std::to_string(state.getSize().width) + "x" + std::to_string(state.getSize().height);
    }
    const auto* terrain = paint.terrain;
    std::string ground = terrain ? "terrain|" + std::to_string(terrain->getExaggeration()) + "|" +
                                       std::to_string(reinterpret_cast<uintptr_t>(terrain->getElevationIndex().get()))
                                 : "flat";
    std::string key;
    if (paint.landmarkGround) key += "|lawns:" + paint.landmarkGround->key;
    if (paint.deckSurfaces && *paint.deckSurfaces)
        key += "|decks:" + std::to_string((*paint.deckSurfaces)->getVersion());
    key += gatherKey;
    bool rearrange = stale;
    {
        const double nowSec = clock();
        const auto c = state.getLatLng();
        const bool movedNow =
            state.isChanging() ||
            (!std::isnan(lastMoveLat) &&
             (std::abs(c.latitude() - lastMoveLat) > 1e-7 || std::abs(c.longitude() - lastMoveLng) > 1e-7 ||
              std::abs(state.getZoom() - lastMoveZoom) > 1e-4 || std::abs(state.getPitch() - lastMovePitch) > 1e-4 ||
              std::abs(state.getBearing() - lastMoveBearing) > 1e-4));
        lastMoveLat = c.latitude();
        lastMoveLng = c.longitude();
        lastMoveZoom = state.getZoom();
        lastMovePitch = state.getPitch();
        lastMoveBearing = state.getBearing();
        if (movedNow) lastCamMoveSec = nowSec;
        cameraMovingFrame = continuous && (movedNow || (nowSec - lastCamMoveSec) < 0.4);
    }
    if (gatherDeferred && !gathering && (!cameraMovingFrame || clock() - lastGatherStartSec >= 1.0)) {
        gatherDeferred = false;
        placedKey.clear();
        gatheredKey.clear();
    }
    if (leaveCheckAt && clock() >= *leaveCheckAt) placedKey.clear();
    if (key != placedKey) {
        placedKey = key;
        groundKey = ground;
        const bool regather = gatherKey != gatheredKey;
        gatheredKey = gatherKey;
        rearrange = place(state, paint, regather) || rearrange;
    } else if (ground != groundKey) {
        // New ground under the same objects (the drawn terrain tiles change as the camera moves): stand them again
        groundKey = ground;
        const auto res = restand(paint);
        if (res == RestandResult::Rejected) {
            rearrange = place(state, paint, false) || rearrange;
        } else if (res == RestandResult::Moved) {
            rearrange = true;
        }
    }

    // Arranged again when the view has moved far enough to change a model's level of detail or a spec's range.
    const double zoom = state.getZoom();
    const auto centre = state.getLatLng();
    const auto now = mercator(centre.longitude(), centre.latitude());
    const double nearLimit = std::max(nearPixelsAt(parameters->renderQuality), 400.0) * mercatorPerPixel(zoom);
    const auto crossed = [&](double threshold) {
        return (arrangedZoom < threshold) != (zoom < threshold);
    };
    bool crossedRange = crossed(farBelowZoom);
    for (const auto& spec : objects::objectSpecs()) crossedRange = crossedRange || crossed(spec.minzoom);
    if (arrangedZoom < 0 || crossedRange || std::abs(zoom - arrangedZoom) >= 0.35 ||
        std::hypot(now[0] - origin[0], now[1] - origin[1]) > nearLimit * 0.35 || parameters->renderQuality != quality) {
        rearrange = true;
    }
    quality = parameters->renderQuality;
    if (rearrange || (layerGroup->empty() && !placed.empty())) {
        // Drawables cleared from under the kept models are built again
        arrange(context, state, stale || (layerGroup->empty() && !modelDraws.empty()));
        stale = false;
    } else if (anyGrowingCutout && clock() >= growingUntil) {
        anyGrowingCutout = false;
        for (auto& [name, draw] : modelDraws) {
            if (!draw.idleSince) updatePartShaders(draw, false);
        }
    }

    // This frame's uniforms.
    const auto& light = paint.evaluatedLight;
    auto position = FillExtrusionBucket::lightPosition(light, state);
    const double lightLength = std::hypot(position[0], position[1], position[2]);
    const double scale = lightLength > 0 ? lightLength : 1;
    const double worldSize = Projection::worldSize(state.getScale());
    const double metresPerUnit = util::M2PI * util::EARTH_RADIUS_M * std::cos(centre.latitude() * pi / 180);
    mat4 matrix;
    // The extrusions' projection, so the two compare depths: near-clipped off terrain, remapped to [0, 1] on it.
    const auto& projection = terrain ? paint.transformParams.projMatrix : paint.transformParams.nearClippedProjMatrix;
    matrix::scale(matrix, projection, worldSize, worldSize, metresPerUnit);
    matrix::translate(matrix, matrix, origin[0], origin[1], 0);
#if !MLN_RENDER_BACKEND_OPENGL
    if (terrain) matrix::remapClipZToUnitRange(matrix);
#endif
    mat4 identity;
    matrix::identity(identity);
    // See-through objects test the depth without writing it, in the 3D layers' range; solid ones take the 3D
    // layers' depth mode from their group, so they and the buildings hide each other.
    if (options.opacity < 1) {
        const auto range = paint.depthModeFor3D().range;
        static_cast<LayerGroup&>(*layerGroup).visitDrawables([&](gfx::Drawable& drawable) {
            drawable.setDepthModeOverride(gfx::DepthMode{
                .func = gfx::DepthFunctionType::LessEqual, .mask = gfx::DepthMaskType::ReadOnly, .range = range});
        });
    }
    props = {};
    props.matrix = util::cast<float>(matrix);
    props.sun_light = util::cast<float>(identity);
    props.light_uv = util::cast<float>(identity);
    props.lighting = {static_cast<float>(-position[0] / scale),
                      static_cast<float>(-position[1] / scale),
                      static_cast<float>(position[2] / scale),
                      ambient};
    updateFlutter(context, state);
    props.clock = {static_cast<float>(std::fmod(clock(), objects::Flutter::clockWrap)),
                   static_cast<float>(clock()),
                   static_cast<float>(options.seasons ? options.year : objects::midsummer),
                   static_cast<float>(placed.empty() ? 1.0 : placed.front().perMetre)};
    props.shadow = {0, 0, 0, 0};
    props.flags = {std::clamp(options.opacity, 0.0f, 1.0f), 0, 0, 0};
    // Draw every frame only while plants are visibly growing/shrinking; schedule a single
    // delayed wake for the quiet grace period instead of spinning at 60 FPS for 1.55 s.
    const double nowSec = clock();
    std::optional<double> nextWakeAt = leaveCheckAt;
    if (gatherDeferred && !gathering) {
        const double deferDue = lastGatherStartSec + 0.35;
        if (!nextWakeAt || deferDue < *nextWakeAt) nextWakeAt = deferDue;
    }
    if (nowSec < growingUntil) {
        if (invalidate) invalidate();
    } else if (nextWakeAt) {
        if (scheduledLeaveWake != *nextWakeAt) {
            scheduledLeaveWake = *nextWakeAt;
            scheduleLeaveWake(*nextWakeAt - nowSec);
        }
    } else if (scheduledLeaveWake >= 0) {
        cancelLeaveWake();
    }
    billboard = light_pools::billboardScale(
        state.getZoom(), state.getFieldOfView(), state.getSize().width, state.getSize().height);
    if (glows) glows->setEnabled(false);
    layerGroup->mutableUniformBuffers().createOrUpdate(idObjectPropsUBO, &props, context);
}

} // namespace mln
