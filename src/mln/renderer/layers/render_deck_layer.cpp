#include <mln/renderer/layers/render_deck_layer.hpp>

#include <mln/decks/beds.hpp>
#include <mln/decks/deck_cover.hpp>
#include <mln/decks/deck_geometry.hpp>
#include <mln/decks/deck_routes.hpp>
#include <mln/decks/roofs.hpp>
#include <mln/decks/route_overlay.hpp>
#include <mln/renderer/update_parameters.hpp>
#include <mln/style/source_impl.hpp>
#include <mln/style/sources/tile_source_impl.hpp>
#include <mln/terrain/footprint_carve.hpp>
#include <mln/terrain/terrain_carver.hpp>
#include <mln/decks/deck_tile_cover.hpp>
#include <mln/decks/mesh_segments.hpp>
#include <mln/gfx/context.hpp>
#include <mln/gfx/cull_face_mode.hpp>
#include <mln/gfx/drawable_builder.hpp>
#include <mln/gfx/index_vector.hpp>
#include <mln/gfx/shader_registry.hpp>
#include <mln/gfx/vertex_vector.hpp>
#include <mln/map/transform_state.hpp>
#include <mln/renderer/buckets/deck_bucket.hpp>
#include <mln/renderer/buckets/fill_extrusion_bucket.hpp>
#include <mln/renderer/layer_group.hpp>
#include <mln/renderer/paint_parameters.hpp>
#include <mln/renderer/render_source.hpp>
#include <mln/renderer/render_terrain.hpp>
#include <mln/renderer/render_tile.hpp>
#include <mln/shaders/deck_layer_ubo.hpp>
#include <mln/shaders/shader_program_base.hpp>
#include <mln/util/convert.hpp>
#include <mln/util/hash.hpp>
#include <mln/util/mat4.hpp>
#include <mln/util/projection.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <unistd.h>

namespace mln {

using namespace decks;

namespace {

std::array<float, 16> identityMatrix() {
    mat4 m;
    matrix::identity(m);
    return util::cast<float>(m);
}

constexpr float minLinePx = 1;
constexpr double railsFrom = 17.5;
constexpr std::array<double, 2> hdFade = {16, 16.6};
/// Metres a deck may stand over the ground.
constexpr double deckReach = 150;
/// Metres from the centre the view's decks are looked for.
constexpr double viewReach = 2500;
/// Bytes of meshes one frame may upload, and of the view's own pieces once the decks cover.
constexpr std::size_t uploadBytes = 4u << 20;
constexpr std::size_t tileUploadBytes = 12u << 20;
/// The depth-range fraction paint and routes are drawn toward the eye, in place of `polygonOffset(-2, -2)`.
constexpr float decalBias = 1.0f / (1 << 17);
/// The terrain carver's owners for the ground carved over decks under a roof, and levelled where a deck comes down to
/// its road, and their ranks: after the landmarks' fills and the tunnels.
constexpr const char* roofedDecksOwner = "roofed-decks";
constexpr const char* deckBedsOwner = "deck-beds";
constexpr int roofedDecksRank = 2;
constexpr int deckBedsRank = 3;
/// Drawn after every part, so a route lies over the paint it shares a deck with.
constexpr uint64_t routeDrawOrder = uint64_t{0xFF} << 48;

decks::Point mercator(const LatLng& latLng) {
    return decks::mercator(latLng.longitude(), latLng.latitude());
}

/// The GPU memory meshes may take: the web's 96 MB on a device with 8 GB or more, down to a third of it.
std::size_t memoryBudget() {
    constexpr double full = 96.0 * (1 << 20);
    const long pages = sysconf(_SC_PHYS_PAGES);
    const long pageSize = sysconf(_SC_PAGE_SIZE);
    if (pages <= 0 || pageSize <= 0) return static_cast<std::size_t>(full);
    const double share = static_cast<double>(pages) * static_cast<double>(pageSize) / (8.0 * (1ull << 30));
    return static_cast<std::size_t>(full * std::clamp(share, 1.0 / 3, 1.0));
}

/// The camera's position in the space a matrix projects from: the point its x, y and w rows send to zero.
std::optional<std::array<double, 3>> eyeOf(const mat4& m) {
    const auto row = [&](int i) {
        return std::array<double, 4>{m[i], m[4 + i], m[8 + i], m[12 + i]};
    };
    const auto a = row(0), b = row(1), c = row(3);
    const auto det3 =
        [](const std::array<double, 3>& x, const std::array<double, 3>& y, const std::array<double, 3>& z) {
            return x[0] * (y[1] * z[2] - y[2] * z[1]) - x[1] * (y[0] * z[2] - y[2] * z[0]) +
                   x[2] * (y[0] * z[1] - y[1] * z[0]);
        };
    const auto minor = [&](int skip) {
        const auto pick = [&](const std::array<double, 4>& v) {
            std::array<double, 3> out{};
            for (int k = 0, j = 0; k < 4; k++) {
                if (k != skip) out[j++] = v[k];
            }
            return out;
        };
        return det3(pick(a), pick(b), pick(c));
    };
    const std::array<double, 4> h = {minor(0), -minor(1), minor(2), -minor(3)};
    if (!h[3]) return std::nullopt;
    return std::array<double, 3>{h[0] / h[3], h[1] / h[3], h[2] / h[3]};
}

std::string tileKey(const CanonicalTileID& id) {
    return std::to_string(id.z) + "/" + std::to_string(id.x) + "/" + std::to_string(id.y);
}

} // namespace

RenderDeckLayer::RenderDeckLayer(Immutable<style::DeckLayer::Impl> impl_)
    : RenderLayer(makeMutable<style::DeckLayerProperties>(std::move(impl_))) {}

RenderDeckLayer::~RenderDeckLayer() = default;

const style::DeckLayer::Impl& RenderDeckLayer::impl() const {
    return static_cast<const style::DeckLayer::Impl&>(*baseImpl);
}

std::optional<RenderDeckLayer::Change> RenderDeckLayer::takeChange() {
    return std::exchange(change, std::nullopt);
}

void RenderDeckLayer::evaluate(const PropertyEvaluationParameters&) {
    passes = RenderPass::Translucent;
    auto properties = makeMutable<style::DeckLayerProperties>(staticImmutableCast<style::DeckLayer::Impl>(baseImpl));
    properties->renderPasses = mln::underlying_type(passes);
    evaluatedProperties = std::move(properties);
}

void RenderDeckLayer::prepare(const LayerPrepareParameters& parameters) {
    RenderLayer::prepare(parameters);
    sourceLoaded = parameters.source->isLoaded();
    still = parameters.mode != MapMode::Continuous;
}

std::size_t RenderDeckLayer::removeAllDrawables() {
    parts.clear();
    drawableOwners.clear();
    castOwners.clear();
    residentBytes = 0;
    routeDrawables.clear();
    routesFor.reset();
    routeVersion = 0;
    routeFrameActive = false;
    if (castGroup) castGroup->clearDrawables();
    return RenderLayer::removeAllDrawables();
}

void RenderDeckLayer::layerRemoved(UniqueChangeRequestVec& changes) {
    release();
    RenderLayer::layerRemoved(changes);
}

void RenderDeckLayer::release() {
    if (carver) {
        carver->clear(roofedDecksOwner);
        carver->clear(deckBedsOwner);
    }
    carvedKey.clear();
    bedGround.reset();
    bedTemplate.clear();
}

void RenderDeckLayer::evict(const std::string& id) {
    const auto it = parts.find(id);
    if (it == parts.end()) return;
    const auto& ids = it->second.drawables;
    if (layerGroup) {
        stats.drawablesRemoved += static_cast<LayerGroup&>(*layerGroup).removeDrawablesIf([&](gfx::Drawable& drawable) {
            return std::ranges::find(ids, drawable.getID()) != ids.end();
        });
    }
    if (castGroup) {
        const auto& casts = it->second.casts;
        static_cast<LayerGroup&>(*castGroup).removeDrawablesIf([&](gfx::Drawable& drawable) {
            return std::ranges::find(casts, drawable.getID()) != casts.end();
        });
    }
    for (const auto& drawableID : ids) drawableOwners.erase(drawableID);
    for (const auto& castID : it->second.casts) castOwners.erase(castID);
    residentBytes -= it->second.bytes;
    parts.erase(it);
}

bool RenderDeckLayer::uploadPart(gfx::Context& context, Part& part) {
    auto segmented = segmentMesh(*part.mesh);
    if (segmented.indices.empty()) return true;
    auto vertices = std::make_shared<gfx::VertexVector<DeckVertex>>();
    vertices->reserve(segmented.vertices.size());
    for (const auto& vertex : segmented.vertices) vertices->emplace_back(vertex);
    const auto vertexCount = vertices->elements();
    auto indices = std::make_shared<gfx::IndexVectorBase>(std::move(segmented.indices));

    auto attributes = context.createVertexAttributeArray();
    const auto share = [&](std::size_t attribute, std::size_t offset, gfx::AttributeDataType type) {
        if (const auto& attr = attributes->set(attribute)) {
            attr->setSharedRawData(vertices, static_cast<uint32_t>(offset), 0, sizeof(DeckVertex), type);
        }
    };
    share(shaders::idDeckPositionVertexAttribute, offsetof(DeckVertex, position), gfx::AttributeDataType::Float3);
    share(shaders::idDeckNormalVertexAttribute, offsetof(DeckVertex, normal), gfx::AttributeDataType::Byte4);
    share(shaders::idDeckSlotsVertexAttribute, offsetof(DeckVertex, slots), gfx::AttributeDataType::UByte4);
    share(shaders::idDeckBiasVertexAttribute, offsetof(DeckVertex, bias), gfx::AttributeDataType::Float);
    share(shaders::idDeckSpreadVertexAttribute, offsetof(DeckVertex, spread), gfx::AttributeDataType::Float3);
    share(shaders::idDeckLiftVertexAttribute, offsetof(DeckVertex, lift), gfx::AttributeDataType::Float);
    // A baked part has no metres along a route; it is drawn with travelled -1, so any value reads as untravelled.
    share(shaders::idDeckAlongVertexAttribute, offsetof(DeckVertex, bias), gfx::AttributeDataType::Float);

    auto& group = static_cast<LayerGroup&>(*layerGroup);
    auto builder = context.createDrawableBuilder(getID());
    if (!builder) return false;
    builder->setShader(shader);
    builder->setIs3D(true);
    builder->setRenderPass(RenderPass::Translucent);
    builder->setEnableColor(true);
    builder->setColorMode(gfx::ColorMode::alphaBlended());
    builder->setCullFaceMode(gfx::CullFaceMode::disabled());
    builder->setEnableStencil(false);
    builder->setEnableDepth(true);
    builder->setDepthType(gfx::DepthMaskType::ReadWrite);
    builder->setVertexAttributes(attributes);

    // A coarser tile's piece draws first, so a finer one's paint over the same deck lands on top; within a part, its
    // biased colour pass, then its true depth, each the deck before its paint, rails and routes.
    for (std::size_t pass = 0; pass < 2; pass++) {
        for (std::size_t range = 0; range < meshRangeCount; range++) {
            const auto& runs = segmented.ranges[range];
            if (runs.empty()) continue;
            SegmentVector segments;
            for (const auto& run : runs) {
                segments.emplace_back(run.vertexOffset, run.indexOffset, run.vertexLength, run.indexLength);
            }
            builder->setDrawPriority(static_cast<gfx::DrawPriority>((uint64_t(part.zoom) << 48) | (part.sequence << 3) |
                                                                    (pass << 2) | range));
            builder->setRawVertices({}, vertexCount, gfx::AttributeDataType::Float3);
            builder->setSegments(gfx::Triangles(), indices, segments.data(), segments.size());
            builder->flush(context);
            for (auto& drawable : builder->clearDrawables()) {
                drawable->setType(pass * meshRangeCount + range);
                part.drawables.push_back(drawable->getID());
                group.addDrawable(std::move(drawable));
                ++stats.drawablesAdded;
            }
        }
    }

    // The deck itself, without its paint, rails or routes, into the sun's depth (the web's `MeshShadow`)
    const auto& deck = segmented.ranges[static_cast<std::size_t>(MeshRange::Deck)];
    if (castShader && castGroup && !deck.empty()) {
        auto castAttributes = context.createVertexAttributeArray();
        if (const auto& attr = castAttributes->set(shaders::idDeckPositionVertexAttribute)) {
            attr->setSharedRawData(vertices, offsetof(DeckVertex, position), 0, sizeof(DeckVertex), gfx::AttributeDataType::Float3);
        }
        if (const auto& attr = castAttributes->set(shaders::idDeckLiftVertexAttribute)) {
            attr->setSharedRawData(vertices, offsetof(DeckVertex, lift), 0, sizeof(DeckVertex), gfx::AttributeDataType::Float);
        }
        auto cast = context.createDrawableBuilder(getID() + "/cast");
        if (cast) {
            cast->setShader(castShader);
            cast->setIs3D(true);
            cast->setRenderPass(RenderPass::Translucent);
            cast->setEnableStencil(false);
            cast->setCullFaceMode(gfx::CullFaceMode::disabled());
            cast->setEnableColor(false);
            cast->setEnableDepth(true);
            cast->setDepthType(gfx::DepthMaskType::ReadWrite);
            cast->setColorMode(gfx::ColorMode::unblended());
            cast->setVertexAttributes(std::move(castAttributes));
            SegmentVector segments;
            for (const auto& run : deck) {
                segments.emplace_back(run.vertexOffset, run.indexOffset, run.vertexLength, run.indexLength);
            }
            cast->setRawVertices({}, vertexCount, gfx::AttributeDataType::Float3);
            cast->setSegments(gfx::Triangles(), indices, segments.data(), segments.size());
            cast->flush(context);
            for (auto& drawable : cast->clearDrawables()) {
                drawable->setDepthBias(gfx::Drawable::DepthBias{.slope = 1.5f, .constant = 2.0f});
                drawable->setDepthModeOverride(gfx::DepthMode{
                    .func = gfx::DepthFunctionType::Less, .mask = gfx::DepthMaskType::ReadWrite, .range = {0, 1}});
                part.casts.push_back(drawable->getID());
                static_cast<LayerGroup&>(*castGroup).addDrawable(std::move(drawable));
            }
        }
    }
    return true;
}

void RenderDeckLayer::update(gfx::ShaderRegistry& shaders,
                             gfx::Context& context,
                             const TransformState& state,
                             const std::shared_ptr<UpdateParameters>& updateParameters,
                             const PaintParameters& paint,
                             const RenderTree&,
                             UniqueChangeRequestVec& changes) {
    if (!shader) shader = context.getGenericShader(shaders, "DeckShader", gfx::ProjectionVariant::Mercator);
    if (!castShader) castShader = context.getGenericShader(shaders, "DeckCastShader", gfx::ProjectionVariant::Mercator);
    if (!shader) return;
    if (!castGroup) castGroup = context.createLayerGroup(layerIndex, /*initialCapacity=*/64, getID() + "/cast", false);
    if (!layerGroup) {
        auto group = context.createLayerGroup(layerIndex, /*initialCapacity=*/64, getID(), /*renderToTerrain=*/false);
        if (!group) return;
        setLayerGroup(std::move(group), changes);
    }
    auto& group = static_cast<LayerGroup&>(*layerGroup);
    const auto& options = impl();

    // The deck-zoom tiles in the cover, and what each carries.
    std::set<CanonicalTileID> present;
    if (renderTiles) {
        for (const RenderTile& tile : *renderTiles) {
            const auto& canonical = tile.getOverscaledTileID().canonical;
            if (canonical.z < deckTileMinZoom) continue;
            const auto key = deckTileOf(canonical);
            std::shared_ptr<const decks::TilePieces> newPieces;
            std::vector<std::string> newMissing;
            if (const auto* data = tile.getLayerRenderData(*baseImpl); data && data->bucket) {
                const auto& bucket = static_cast<const DeckBucket&>(*data->bucket);
                newPieces = bucket.pieces;
                newMissing = bucket.missing;
            }
            const bool isFirst = present.insert(key).second;
            auto it = tiles.find(key);
            if (it == tiles.end()) {
                TileEntry entry{.pieces = std::move(newPieces), .missing = std::move(newMissing), .pieceIDs = {}};
                if (entry.pieces) {
                    const auto prefix = tileKey(key) + "|";
                    const auto& pieces = entry.pieces->tile.pieces;
                    entry.pieceIDs.reserve(pieces.size());
                    for (std::size_t i = 0; i < pieces.size(); i++) {
                        entry.pieceIDs.push_back(prefix + std::to_string(i) + "|" + pieces[i].file);
                    }
                }
                tiles.emplace(key, std::move(entry));
            } else if (isFirst || newPieces) {
                if (it->second.pieces != newPieces) {
                    it->second.pieces = std::move(newPieces);
                    it->second.pieceIDs.clear();
                    if (it->second.pieces) {
                        const auto prefix = tileKey(key) + "|";
                        const auto& pieces = it->second.pieces->tile.pieces;
                        it->second.pieceIDs.reserve(pieces.size());
                        for (std::size_t i = 0; i < pieces.size(); i++) {
                            it->second.pieceIDs.push_back(prefix + std::to_string(i) + "|" + pieces[i].file);
                        }
                    }
                }
                it->second.missing = std::move(newMissing);
            }
        }
    }

    // A tile draws until all its area is drawn by its children; a tile dropped from the cover draws on until what
    // replaced it covers its area.
    const HeldTile held = [&](const CanonicalTileID& id) {
        return present.contains(id);
    };
    std::set<CanonicalTileID> drawn;
    for (const auto& id : present) {
        if (!childrenDrawn(id, held)) drawn.insert(id);
    }
    const HeldTile heldNow = [&](const CanonicalTileID& id) {
        return drawn.contains(id);
    };
    for (const auto& id : drawnTiles) {
        if (!drawn.contains(id) && tiles.contains(id) && !coveredBy(id, heldNow)) drawn.insert(id);
    }
    drawnTiles = drawn;
    std::erase_if(tiles,
                  [&](const auto& entry) { return !present.contains(entry.first) && !drawn.contains(entry.first); });

    // The view, padded by a quarter, and the view itself, both within reach of the centre.
    const Size size = state.getSize();
    const double pitch = state.getPitch();
    const double horizon = std::tan(std::numbers::pi / 2 - pitch) * state.getCameraToCenterDistance() * 0.85;
    const double top = std::clamp(size.height / 2.0 - horizon, 0.0, static_cast<double>(size.height));
    Bounds corners{.minX = 1, .minY = 1, .maxX = 0, .maxY = 0};
    for (const auto& [x, y] : std::array<std::array<double, 2>, 4>{{{0, top},
                                                                    {double(size.width), top},
                                                                    {double(size.width), double(size.height)},
                                                                    {0, double(size.height)}}}) {
        const auto p = mercator(state.screenCoordinateToLatLng({x, y}));
        corners = {.minX = std::min(corners.minX, p[0]),
                   .minY = std::min(corners.minY, p[1]),
                   .maxX = std::max(corners.maxX, p[0]),
                   .maxY = std::max(corners.maxY, p[1])};
    }
    const auto center = mercator(state.getLatLng());
    const double reach = viewReach / metresPerUnit(center[1]);
    const double pad = std::max(corners.maxX - corners.minX, corners.maxY - corners.minY) * 0.25;
    const auto clamp = [&](double by) {
        return Bounds{.minX = std::max(corners.minX - by, center[0] - reach),
                      .minY = std::max(corners.minY - by, center[1] - reach),
                      .maxX = std::min(corners.maxX + by, center[0] + reach),
                      .maxY = std::min(corners.maxY + by, center[1] + reach)};
    };
    const Bounds view = clamp(pad), core = clamp(0);
    const double lean = deckReach * std::tan(std::min(pitch, 85 * std::numbers::pi / 180)) /
                        metresPerUnit(corners.maxY);
    const Bounds sight{.minX = corners.minX - lean,
                       .minY = corners.minY - lean,
                       .maxX = corners.maxX + lean,
                       .maxY = corners.maxY + lean};

    // The pieces the drawn tiles hold in view.
    struct Wanted {
        const std::string* id;
        uint8_t zoom;
        std::shared_ptr<const TilePieces> owner;
        const DeckMesh* mesh;
        bool inView;
    };
    std::vector<Wanted> wanted;
    bool missing = false;
    bool failed = false;
    for (const auto& id : drawn) {
        const auto bounds = tileBounds(id);
        if (!meets(bounds, view)) continue;
        const auto& entry = tiles.at(id);
        const bool inView = meets(bounds, core);
        missing = missing || !entry.missing.empty();
        if (!entry.pieces) continue;
        if (entry.pieces->error || !entry.pieces->tile.failed.empty()) {
            failed = failed || inView;
            continue;
        }
        const auto& pieces = entry.pieces->tile.pieces;
        for (std::size_t i = 0; i < pieces.size(); i++) {
            wanted.push_back({.id = &entry.pieceIDs[i],
                              .zoom = id.z,
                              .owner = entry.pieces,
                              .mesh = &pieces[i].mesh,
                              .inView = inView});
        }
    }
    std::ranges::stable_sort(wanted, [](const Wanted& a, const Wanted& b) { return a.inView > b.inView; });

    // Uploads, the view's own pieces first, a few megabytes a frame: the view's go up together until the decks cover.
    pending = false;
    std::size_t spent = 0;
    std::unordered_set<const DeckMesh*> wantedMeshes;
    wantedMeshes.reserve(wanted.size());
    for (const auto& want : wanted) {
        wantedMeshes.insert(want.mesh);
        if (const auto it = parts.find(*want.id); it != parts.end()) {
            if (it->second.mesh == want.mesh) continue;
            evict(*want.id);
        }
        const auto bytes = gpuBytes(*want.mesh);
        if (!still && spent > uploadBytes && (!want.inView || (covered && spent > tileUploadBytes))) {
            pending = true;
            continue;
        }
        Part part{.zoom = want.zoom,
                  .sequence = ++sequence,
                  .owner = want.owner,
                  .mesh = want.mesh,
                  .extent = extentOf(*want.mesh),
                  .perUnit = metresPerUnit(want.mesh->origin[1]),
                  .bytes = bytes,
                  .drawables = {},
                  .casts = {}};
        if (!uploadPart(context, part)) continue;
        spent += bytes;
        residentBytes += bytes;
        auto [inserted, _] = parts.emplace(*want.id, std::move(part));
        for (const auto id : inserted->second.drawables) drawableOwners[id] = &inserted->second;
        for (const auto id : inserted->second.casts) castOwners[id] = &inserted->second;
    }
    static const std::size_t budget = memoryBudget();
    if (residentBytes > budget) {
        std::unordered_set<std::string_view> wantedIDs;
        wantedIDs.reserve(wanted.size());
        for (const auto& want : wanted) wantedIDs.insert(*want.id);
        for (auto it = parts.begin(); it != parts.end() && residentBytes > budget;) {
            const auto id = it++->first;
            if (!wantedIDs.contains(id)) evict(id);
        }
    }

    // Whether the decks stand in for the flat bridges.
    std::size_t inView = 0, resident = 0;
    for (const auto& want : wanted) {
        if (!want.inView) continue;
        inView++;
        if (parts.contains(*want.id)) resident++;
    }
    covered = deckCover(
        covered,
        {.missing = missing, .failed = failed, .wanted = inView, .resident = resident, .settled = sourceLoaded});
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
        lastCameraMoveTime = updateParameters->timePoint;
        cameraEverMoved = true;
    }
    constexpr auto gestureCooldown = Milliseconds(400);
    const bool cameraMoving =
        !still && (camMovedNow || (cameraEverMoved && (updateParameters->timePoint - lastCameraMoveTime) < gestureCooldown));

    const float exaggeration = paint.terrain ? paint.terrain->getExaggeration() : 1.0f;
    std::size_t shownHash = util::hash(covered, exaggeration);
    if (covered) {
        for (const auto& want : wanted) {
            if (parts.contains(*want.id)) {
                util::hash_combine(shownHash, reinterpret_cast<std::uintptr_t>(want.mesh));
            }
        }
    }
    if (!hasDisplayed || shownHash != displayedHash || surfacesDeferred) {
        if (cameraMoving && hasDisplayed) {
            surfacesDeferred = true;
            if (invalidate) invalidate();
        } else {
            hasDisplayed = true;
            displayedHash = shownHash;
            surfacesDeferred = false;
            std::vector<std::string> residentIDs;
            if (covered) {
                residentIDs.reserve(wanted.size());
                for (const auto& want : wanted) {
                    if (parts.contains(*want.id)) residentIDs.push_back(*want.id);
                }
                std::ranges::sort(residentIDs);
            }
            change = Change{
                .version = ++version, .covered = covered, .surfaces = std::nullopt, .laid = std::nullopt, .decks = true};
            rebuildSurfaces(residentIDs, exaggeration);
            change->surfaces = surfaces;
        }
    }
    if (paint.deckSurfaces) *paint.deckSurfaces = surfaces;
    if (options.routes != routesFor || routeVersion != version) rebuildRoute(context);
    if (cameraMoving && !carvedKey.empty()) {
        carveDeferred = true;
    } else {
        carveDeferred = false;
        carve(*updateParameters, paint);
    }
    if (carveDeferred && invalidate) invalidate();

    // This frame's uniforms.
    const bool drawing = covered || (!missing && !failed);
    const double zoom = state.getZoom();
    const float hd = options.hdRoads
                         ? static_cast<float>(std::clamp((zoom - hdFade[0]) / (hdFade[1] - hdFade[0]), 0.0, 1.0))
                         : 0.0f;
    const bool rails = zoom >= railsFrom;
    const bool ghost = options.opacity < 1;
    auto light = FillExtrusionBucket::lightPosition(paint.evaluatedLight, state);
    const float length = std::hypot(light[0], light[1], light[2]);
    for (auto& v : light) v /= length > 0 ? length : 1;
    const double worldSize = Projection::worldSize(state.getScale());
    props = {};
    for (std::size_t i = 0; i < deckMaterials.size(); i++) {
        const auto& c = options.palette.colors[i];
        props.palette[i] = {c[0], c[1], c[2], 1};
    }
    props.deck_light = {light[0], light[1], light[2], FillExtrusionBucket::lightIntensity(paint.evaluatedLight)};
    props.view = {static_cast<float>(size.width * paint.pixelRatio),
                  static_cast<float>(size.height * paint.pixelRatio),
                  hd,
                  0.0f};
    // A deck's top is shaded as the terrain shades the road draped on it, so it meets that road in one colour
    const float relief = paint.terrain ? paint.terrain->getImpl()->shading : 0.0f;
    props.params = {minLinePx * paint.pixelRatio, exaggeration, relief, std::clamp(options.opacity, 0.0f, 1.0f)};
    group.mutableUniformBuffers().createOrUpdate(shaders::idDeckPropsUBO, &props, context);

    const auto& projection = paint.transformParams.projMatrix;
    casting = options.drawn && covered && !parts.empty();
    castExaggeration = exaggeration;

    // Precompute per-part transform and eye once per visible part rather than once per drawable pass/range.
    for (auto& [id, part] : parts) {
        const bool inWanted = wantedMeshes.contains(part.mesh);
        part.frameActive = options.drawn && drawing && inWanted && meets(part.extent, sight);
        if (!part.frameActive) continue;
        const auto& origin = part.mesh->origin;
        const double perUnit = part.perUnit;
        mat4 world;
        matrix::scale(world, projection, worldSize, worldSize, perUnit);
        const auto eye = eyeOf(world);
        mat4 matrix;
        matrix::translate(matrix, world, origin[0], origin[1], 0);
#if !MLN_RENDER_BACKEND_OPENGL
        matrix::remapClipZToUnitRange(matrix);
#endif
        part.frameMatrix = util::cast<float>(matrix);
        part.frameEye = {eye ? static_cast<float>((*eye)[0] - origin[0]) : 0.0f,
                         eye ? static_cast<float>((*eye)[1] - origin[1]) : 0.0f,
                         eye ? static_cast<float>((*eye)[2]) : 0.0f};
        part.framePerMetre0 =
            eye ? static_cast<float>((part.mesh->lifted ? 1.0 : exaggeration) / perUnit) : 0.0f;
    }

    if (castGroup) {
        static_cast<LayerGroup&>(*castGroup).visitDrawables([&](gfx::Drawable& drawable) {
            const auto owner = castOwners.find(drawable.getID());
            drawable.setEnabled(casting && owner != castOwners.end() && wantedMeshes.contains(owner->second->mesh));
        });
    }

    routeFrameActive = false;
    const auto drawRoute = [&](gfx::Drawable& drawable) {
        const auto pass = drawable.getType() / meshRangeCount;
        const bool enabled = options.drawn && drawing && covered && !(ghost && pass == 0);
        drawable.setEnabled(enabled);
        if (!enabled) return;
        drawable.setDepthModeOverride(
            gfx::DepthMode{.func = gfx::DepthFunctionType::LessEqual,
                           .mask = pass == 1 && !ghost ? gfx::DepthMaskType::ReadWrite : gfx::DepthMaskType::ReadOnly,
                           .range = {0, 1}});
        if (!routeFrameActive) {
            const double perUnit = metresPerUnit(routeOrigin[1]);
            mat4 world;
            matrix::scale(world, projection, worldSize, worldSize, perUnit);
            const auto eye = eyeOf(world);
            mat4 matrix;
            matrix::translate(matrix, world, routeOrigin[0], routeOrigin[1], 0);
#if !MLN_RENDER_BACKEND_OPENGL
            matrix::remapClipZToUnitRange(matrix);
#endif
            routeUBO = shaders::DeckDrawableUBO{
                .matrix = util::cast<float>(matrix),
                .eye = {eye ? static_cast<float>((*eye)[0] - routeOrigin[0]) : 0.0f,
                        eye ? static_cast<float>((*eye)[1] - routeOrigin[1]) : 0.0f,
                        eye ? static_cast<float>((*eye)[2]) : 0.0f,
                        eye ? static_cast<float>(1 / perUnit) : 0.0f},
                .flags = {static_cast<float>(options.travelled), 1.0f, decalBias, 0.0f},
                .sun_light = identityMatrix(),
                .occlusion_uv = identityMatrix(),
            };
            routeFrameActive = true;
        }
        auto ubo = routeUBO;
        if (pass != 0) ubo.eye[3] = 0.0f;
        drawable.mutableUniformBuffers().createOrUpdate(shaders::idDeckDrawableUBO, &ubo, context);
    };
    const auto identity = identityMatrix();
    group.visitDrawables([&](gfx::Drawable& drawable) {
        if (!routeDrawables.empty() && std::ranges::find(routeDrawables, drawable.getID()) != routeDrawables.end()) {
            return drawRoute(drawable);
        }
        const auto owner = drawableOwners.find(drawable.getID());
        const Part* part = owner == drawableOwners.end() ? nullptr : owner->second;
        const auto pass = drawable.getType() / meshRangeCount;
        const auto range = static_cast<MeshRange>(drawable.getType() % meshRangeCount);
        const bool enabled = part && part->frameActive && !(ghost && pass == 0) &&
                             (range != MeshRange::Paint || hd > 0) && (range != MeshRange::Rails || rails);
        drawable.setEnabled(enabled);
        if (!enabled) return;

        // The colour pass draws the touchdowns toward the eye, over terrain a little too high, and writes no depth;
        // the second pass writes the true depth anything drawn later meets. Paint is a decal over the deck.
        const bool writeDepth = pass == 1 && !ghost && range != MeshRange::Paint;
        drawable.setDepthModeOverride(
            gfx::DepthMode{.func = gfx::DepthFunctionType::LessEqual,
                           .mask = writeDepth ? gfx::DepthMaskType::ReadWrite : gfx::DepthMaskType::ReadOnly,
                           .range = {0, 1}});

        const shaders::DeckDrawableUBO ubo{
            .matrix = part->frameMatrix,
            .eye = {part->frameEye[0], part->frameEye[1], part->frameEye[2], pass == 0 ? part->framePerMetre0 : 0.0f},
            .flags = {-1.0f, part->mesh->lifted ? 1.0f : 0.0f, range == MeshRange::Deck ? 0.0f : decalBias, 0.0f},
            .sun_light = identity,
            .occlusion_uv = identity,
        };
        drawable.mutableUniformBuffers().createOrUpdate(shaders::idDeckDrawableUBO, &ubo, context);
    });
}

bool RenderDeckLayer::hasCasts() const {
    return casting;
}

void RenderDeckLayer::castKey(std::vector<double>& key) const {
    key.insert(key.end(), {static_cast<double>(version), castExaggeration, casting ? 1.0 : 0.0});
}

void RenderDeckLayer::drawCast(
    bool sun, RenderOrchestrator& orchestrator, PaintParameters& parameters, const shading::Mat4& toClip, double) {
    if (!sun || !casting || !castGroup || castGroup->empty()) return;
    static_cast<LayerGroup&>(*castGroup).visitDrawables([&](gfx::Drawable& drawable) {
        if (!drawable.getEnabled()) return;
        const auto owner = castOwners.find(drawable.getID());
        if (owner == castOwners.end()) return;
        const auto& origin = owner->second->mesh->origin;
        mat4 about;
        matrix::identity(about);
        matrix::translate(about, about, origin[0], origin[1], 0);
        mat4 clip;
        std::copy(toClip.begin(), toClip.end(), clip.begin());
        matrix::multiply(clip, clip, about);
        auto m = util::cast<float>(clip);
#if !MLN_RENDER_BACKEND_OPENGL
        // Metal clips z to [0, 1]: the depth the receivers compare is the GL clip z, halved and lifted
        for (int c = 0; c < 4; c++) m[c * 4 + 2] = (m[c * 4 + 2] + m[c * 4 + 3]) * 0.5f;
#endif
        const shaders::DeckCastUBO ubo{
            .matrix = m,
            .params = {static_cast<float>(castExaggeration), owner->second->mesh->lifted ? 1.0f : 0.0f, 0, 0}};
        drawable.mutableUniformBuffers().createOrUpdate(shaders::idDeckCastUBO, &ubo, parameters.context);
    });
    castGroup->render(orchestrator, parameters);
}

void RenderDeckLayer::uploadCasts(gfx::UploadPass& uploadPass) {
    if (castGroup) castGroup->upload(uploadPass);
}

void RenderDeckLayer::receive(gfx::Context& context, const RenderShading& shading) {
    if (!layerGroup) return;
    const auto about = [](const shading::Mat4& map, const decks::Point& origin) {
        mat4 translated;
        matrix::identity(translated);
        matrix::translate(translated, translated, origin[0], origin[1], 0);
        mat4 out;
        std::copy(map.begin(), map.end(), out.begin());
        matrix::multiply(out, out, translated);
        return util::cast<float>(out);
    };
    const auto* sun = shading.getSunLight();
    const auto* occlusion = shading.getOcclusionUV();
    // A vertex lying on the ground darkens with the ground's occlusion by the touchdown bias it has
    props.view[3] = occlusion ? static_cast<float>(touchdown.bias) : 0.0f;
    layerGroup->mutableUniformBuffers().createOrUpdate(shaders::idDeckPropsUBO, &props, context);
    layerGroup->mutableUniformBuffers().set(shaders::idDeckShadingUBO, shading.getUniformBuffer(true));
    const auto& sunTexture = shading.getSunTexture();
    const auto& occlusionTexture = shading.getOcclusionTexture();
    const auto identity = identityMatrix();
    if (sun || occlusion) {
        for (auto& [id, part] : parts) {
            if (!part.frameActive) continue;
            part.frameSunLight = sun ? about(sun->light, part.mesh->origin) : identity;
            part.frameOcclusionUV = occlusion ? about(*occlusion, part.mesh->origin) : identity;
        }
    }
    const auto routeSun = (sun && routeFrameActive) ? about(sun->light, routeOrigin) : identity;
    const auto routeOcc = (occlusion && routeFrameActive) ? about(*occlusion, routeOrigin) : identity;
    static_cast<LayerGroup&>(*layerGroup).visitDrawables([&](gfx::Drawable& drawable) {
        drawable.setTexture(sunTexture, shaders::idDeckSunShadowTexture);
        drawable.setTexture(occlusionTexture, shaders::idDeckOcclusionTexture);
        if (!drawable.getEnabled() || (!sun && !occlusion)) return;
        if (!routeDrawables.empty() && std::ranges::find(routeDrawables, drawable.getID()) != routeDrawables.end()) {
            if (!routeFrameActive) return;
            auto ubo = routeUBO;
            const auto pass = drawable.getType() / meshRangeCount;
            if (pass != 0) ubo.eye[3] = 0.0f;
            ubo.sun_light = routeSun;
            ubo.occlusion_uv = routeOcc;
            drawable.mutableUniformBuffers().createOrUpdate(shaders::idDeckDrawableUBO, &ubo, context);
            return;
        }
        const auto owner = drawableOwners.find(drawable.getID());
        if (owner == drawableOwners.end() || !owner->second->frameActive) return;
        const Part* part = owner->second;
        const auto pass = drawable.getType() / meshRangeCount;
        const auto range = static_cast<MeshRange>(drawable.getType() % meshRangeCount);
        const shaders::DeckDrawableUBO ubo{
            .matrix = part->frameMatrix,
            .eye = {part->frameEye[0], part->frameEye[1], part->frameEye[2], pass == 0 ? part->framePerMetre0 : 0.0f},
            .flags = {-1.0f, part->mesh->lifted ? 1.0f : 0.0f, range == MeshRange::Deck ? 0.0f : decalBias, 0.0f},
            .sun_light = part->frameSunLight,
            .occlusion_uv = part->frameOcclusionUV,
        };
        drawable.mutableUniformBuffers().createOrUpdate(shaders::idDeckDrawableUBO, &ubo, context);
    });
}

void RenderDeckLayer::rebuildSurfaces(const std::vector<std::string>& resident, double exaggeration) {
    surfaceParts = resident;
    if (resident.empty()) {
        surfaces = nullptr;
        return;
    }
    std::vector<DeckSurfaceIndex::Part> indexed;
    indexed.reserve(resident.size());
    for (const auto& id : resident) {
        const auto& part = parts.at(id);
        indexed.push_back({.owner = part.owner, .mesh = part.mesh});
    }
    surfaces = std::make_shared<const DeckSurfaceIndex>(std::move(indexed), exaggeration, version);
}

void RenderDeckLayer::removeRoute() {
    if (layerGroup && !routeDrawables.empty()) {
        stats.drawablesRemoved += static_cast<LayerGroup&>(*layerGroup).removeDrawablesIf([&](gfx::Drawable& drawable) {
            return std::ranges::find(routeDrawables, drawable.getID()) != routeDrawables.end();
        });
    }
    routeDrawables.clear();
}

void RenderDeckLayer::rebuildRoute(gfx::Context& context) {
    removeRoute();
    const auto& routes = impl().routes;
    routesFor = routes;
    routeVersion = version;
    if (!routes) return;

    std::map<std::string, std::vector<DeckRouteSpan>> laid;
    for (const auto& [id, route] : *routes) laid[id];
    std::vector<RouteVertex> vertices;
    if (covered && surfaces && !surfaceParts.empty()) {
        std::vector<const DeckSurface*> decks;
        for (const auto* stand : surfaces->stands()) decks.push_back(&stand->surface);
        std::vector<std::string> ids;
        std::vector<RouteLine> lines;
        for (const auto& [id, route] : *routes) {
            ids.push_back(id);
            lines.push_back(routeLineOf(route));
        }
        routeOrigin = parts.at(surfaceParts.front()).mesh->origin;
        const auto spans = routeOverlay(vertices, lines, decks, routeOrigin);
        for (std::size_t i = 0; i < spans.size(); i++) {
            auto& out = laid[ids[i]];
            out.insert(out.end(), spans[i].begin(), spans[i].end());
        }
    }
    if (!change)
        change = Change{
            .version = version, .covered = covered, .surfaces = std::nullopt, .laid = std::nullopt, .decks = false};
    change->laid = std::move(laid);
    if (vertices.empty() || !layerGroup || !shader) return;

    auto buffer = std::make_shared<gfx::VertexVector<RouteVertex>>();
    buffer->reserve(vertices.size());
    for (const auto& vertex : vertices) buffer->emplace_back(vertex);
    // Triangles listed in order: indexed in runs a 16-bit index reaches, each a whole number of triangles.
    constexpr std::size_t run = 65535 - 65535 % 3;
    std::vector<uint16_t> indexData;
    indexData.reserve(vertices.size());
    SegmentVector segments;
    for (std::size_t from = 0; from < vertices.size(); from += run) {
        const std::size_t count = std::min(run, vertices.size() - from);
        for (std::size_t k = 0; k < count; k++) indexData.push_back(static_cast<uint16_t>(k));
        segments.emplace_back(from, from, count, count);
    }
    auto indices = std::make_shared<gfx::IndexVectorBase>(std::move(indexData));
    auto attributes = context.createVertexAttributeArray();
    const auto share = [&](std::size_t attribute, std::size_t offset, gfx::AttributeDataType type) {
        if (const auto& attr = attributes->set(attribute)) {
            attr->setSharedRawData(buffer, static_cast<uint32_t>(offset), 0, sizeof(RouteVertex), type);
        }
    };
    share(shaders::idDeckPositionVertexAttribute, offsetof(RouteVertex, position), gfx::AttributeDataType::Float3);
    share(shaders::idDeckNormalVertexAttribute, offsetof(RouteVertex, normal), gfx::AttributeDataType::Byte4);
    share(shaders::idDeckSlotsVertexAttribute, offsetof(RouteVertex, slots), gfx::AttributeDataType::UByte4);
    share(shaders::idDeckBiasVertexAttribute, offsetof(RouteVertex, bias), gfx::AttributeDataType::Float);
    share(shaders::idDeckSpreadVertexAttribute, offsetof(RouteVertex, spread), gfx::AttributeDataType::Float3);
    share(shaders::idDeckLiftVertexAttribute, offsetof(RouteVertex, lift), gfx::AttributeDataType::Float);
    share(shaders::idDeckAlongVertexAttribute, offsetof(RouteVertex, along), gfx::AttributeDataType::Float);

    auto builder = context.createDrawableBuilder(getID() + ":route");
    if (!builder) return;
    builder->setShader(shader);
    builder->setIs3D(true);
    builder->setRenderPass(RenderPass::Translucent);
    builder->setEnableColor(true);
    builder->setColorMode(gfx::ColorMode::alphaBlended());
    builder->setCullFaceMode(gfx::CullFaceMode::disabled());
    builder->setEnableStencil(false);
    builder->setEnableDepth(true);
    builder->setDepthType(gfx::DepthMaskType::ReadWrite);
    builder->setVertexAttributes(attributes);
    auto& group = static_cast<LayerGroup&>(*layerGroup);
    for (std::size_t pass = 0; pass < 2; pass++) {
        builder->setDrawPriority(
            static_cast<gfx::DrawPriority>(routeDrawOrder | (pass << 2) | static_cast<uint64_t>(MeshRange::Routes)));
        builder->setRawVertices({}, buffer->elements(), gfx::AttributeDataType::Float3);
        builder->setSegments(gfx::Triangles(), indices, segments.data(), segments.size());
        builder->flush(context);
        for (auto& drawable : builder->clearDrawables()) {
            drawable->setType(pass * meshRangeCount + static_cast<std::size_t>(MeshRange::Routes));
            routeDrawables.push_back(drawable->getID());
            group.addDrawable(std::move(drawable));
            ++stats.drawablesAdded;
        }
    }
}

void RenderDeckLayer::carve(const UpdateParameters& parameters, const PaintParameters& paint) {
    if (carver != paint.terrainCarver) release();
    carver = paint.terrainCarver;
    const Tileset* tileset = nullptr;
    if (paint.terrain && carver) {
        for (const auto& source : *parameters.sources) {
            if (source->id != paint.terrain->getSourceID() || source->type != style::SourceType::RasterDEM) continue;
            const auto& dem = static_cast<const style::TileSource::Impl&>(*source).tileset;
            if (dem && !dem->tiles.empty()) tileset = &*dem;
        }
    }
    if (!tileset) {
        if (!carvedKey.empty() || bedGround) release();
        return;
    }
    const auto stands = impl().drawn && surfaces ? surfaces->stands() : std::vector<const Stand*>{};
    if (!stands.empty() && (!bedGround || bedTemplate != tileset->tiles.front())) {
        bedTemplate = tileset->tiles.front();
        const auto zoom = static_cast<uint8_t>(std::min<int>(tileset->zoomRange.max, 15));
        bedGround = std::make_unique<terrain::GroundSampler>(
            terrain::fileSourceHeights(parameters.fileSource, *tileset),
            terrain::GroundSampler::Options{
                .zoom = zoom, .minZoom = static_cast<uint8_t>(std::max(0, zoom - 5)), .capacity = 24, .onLoad = [this] {
                    bedRevision++;
                    if (invalidate) invalidate();
                }});
    }
    const auto key = stands.empty() ? std::string("none")
                                    : std::to_string(surfaces->getVersion()) + "|" + std::to_string(bedRevision);
    if (key == carvedKey) return;
    carvedKey = key;

    terrain::TerrainCarver::Carvings roofs;
    for (auto& [name, footprint] : roofCuts(stands))
        roofs.emplace_back(name, terrain::cutCarving(std::move(footprint)));
    carver->set(roofedDecksOwner, std::move(roofs), {.rank = roofedDecksRank, .focus = true, .widens = false});

    terrain::TerrainCarver::Carvings carvings;
    if (bedGround && !stands.empty()) {
        auto beds = std::make_shared<const std::vector<Bed>>(
            bedsOf(stands, [&](const decks::Point& p) { return bedGround->at(p); }));
        for (std::size_t i = 0; i < beds->size(); i++) carvings.emplace_back((*beds)[i].key, bedCarving(beds, i));
    }
    carver->set(deckBedsOwner, std::move(carvings), {.rank = deckBedsRank, .focus = true, .widens = false});
}

} // namespace mln
