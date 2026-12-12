#include <mln/renderer/layers/render_tunnel_layer.hpp>

#include <mln/gfx/context.hpp>
#include <mln/gfx/cull_face_mode.hpp>
#include <mln/gfx/drawable_builder.hpp>
#include <mln/gfx/index_vector.hpp>
#include <mln/gfx/shader_group.hpp>
#include <mln/gfx/shader_registry.hpp>
#include <mln/gfx/vertex_attribute.hpp>
#include <mln/map/transform_state.hpp>
#include <mln/renderer/buckets/tunnel_bucket.hpp>
#include <mln/renderer/layer_group.hpp>
#include <mln/renderer/layers/tunnel_layer_tweaker.hpp>
#include <mln/renderer/paint_parameters.hpp>
#include <mln/renderer/render_terrain.hpp>
#include <mln/shaders/deck_layer_ubo.hpp>
#include <mln/util/mat4.hpp>
#include <mln/renderer/render_tile.hpp>
#include <mln/shaders/segment.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/terrain/terrain_carver.hpp>
#include <mln/util/projection.hpp>

#include <algorithm>
#include <map>

namespace mln {

using namespace shaders;

namespace {

/// Stencil marks: a cut's lid, and a mouth, through which alone the bore is drawn
constexpr int32_t lidMark = 1;
constexpr int32_t mouthMark = 2;

/// Triangles drawn from one stretch of vertices; the indices of each stretch count from its start
constexpr std::size_t segmentVertices = 65535;

struct TunnelVertex {
    std::array<float, 3> position;
    std::array<float, 3> normal;
    std::array<float, 3> color;
};

const style::TunnelLayerImpl& impl(const Immutable<style::Layer::Impl>& impl) {
    assert(impl->getTypeInfo() == style::TunnelLayerImpl::staticTypeInfo());
    return static_cast<const style::TunnelLayerImpl&>(*impl);
}

/// The triangles of the vertices from `from` to `to`, a segment for each stretch they reach into
std::vector<SegmentBase> segments(std::size_t from, std::size_t to, std::size_t count) {
    std::vector<SegmentBase> out;
    for (std::size_t start = from - from % segmentVertices; start < to; start += segmentVertices) {
        const std::size_t first = std::max(from, start);
        const std::size_t last = std::min(to, start + segmentVertices);
        out.emplace_back(start, first, std::min(segmentVertices, count - start), last - first);
    }
    return out;
}

gfx::StencilMode stencil(gfx::StencilMode::Test test, int32_t ref, gfx::StencilOpType pass) {
    return {.test = test,
            .ref = ref,
            .mask = 0xFF,
            .fail = gfx::StencilOpType::Keep,
            .depthFail = gfx::StencilOpType::Keep,
            .pass = pass};
}

gfx::DepthMode depth(gfx::DepthFunctionType func, gfx::DepthMaskType mask, Range<float> range = {0, 1}) {
    return {.func = func, .mask = mask, .range = range};
}

const gfx::StencilMode noStencil = stencil(gfx::StencilMode::Always{}, 0, gfx::StencilOpType::Keep);
const gfx::StencilMode insideLids = stencil(gfx::StencilMode::LessEqual{0xFF}, lidMark, gfx::StencilOpType::Keep);
const gfx::StencilMode insideMouths = stencil(gfx::StencilMode::Equal{0xFF}, mouthMark, gfx::StencilOpType::Keep);
const gfx::DepthMode tested = depth(gfx::DepthFunctionType::LessEqual, gfx::DepthMaskType::ReadWrite);
const gfx::DepthMode testedReadOnly = depth(gfx::DepthFunctionType::LessEqual, gfx::DepthMaskType::ReadOnly);
const gfx::DepthMode farPlane = depth(gfx::DepthFunctionType::Always, gfx::DepthMaskType::ReadWrite, {1, 1});

gfx::StencilMode mark(int32_t ref) {
    return stencil(gfx::StencilMode::Always{}, ref, gfx::StencilOpType::Replace);
}

const RenderTunnelLayer::Step exposedFloorsStep{"exposed-floors", true, tested, insideMouths};

} // namespace

RenderTunnelLayer::RenderTunnelLayer(Immutable<style::TunnelLayerImpl> impl_)
    : RenderLayer(makeMutable<style::TunnelLayerProperties>(std::move(impl_))) {}

RenderTunnelLayer::~RenderTunnelLayer() = default;

void RenderTunnelLayer::evaluate(const PropertyEvaluationParameters&) {
    passes = RenderPass::Translucent;
    auto properties = makeMutable<style::TunnelLayerProperties>(staticImmutableCast<style::TunnelLayerImpl>(baseImpl));
    properties->renderPasses = mln::underlying_type(passes);
    evaluatedProperties = std::move(properties);
}

void RenderTunnelLayer::layerChanged(const TransitionParameters& parameters,
                                     const Immutable<style::Layer::Impl>& newLayer,
                                     UniqueChangeRequestVec& changes) {
    RenderLayer::layerChanged(parameters, newLayer, changes);
    stale = true;
}

void RenderTunnelLayer::layerRemoved(UniqueChangeRequestVec& changes) {
    release();
    RenderLayer::layerRemoved(changes);
}

void RenderTunnelLayer::release() {
    if (carver) carver->clear(tunnels::carverOwner);
    removeAllDrawables();
    if (castGroup) castGroup->clearDrawables();
    castVersion++;
    builtKey.clear();
    built = {};
    exposedKey.reset();
    stale = true;
}

RenderTunnelLayer::Served RenderTunnelLayer::served(const TransformState& state) const {
    Served out;
    auto& cuts = out.cuts;
    if (!renderTiles || state.getZoom() < tunnels::minZoom) return out;
    // By the tile, so turning the camera within them changes nothing: x, then y, as the web reads them
    std::vector<const RenderTile*> tiles;
    for (const RenderTile& tile : *renderTiles) tiles.push_back(&tile);
    std::ranges::stable_sort(tiles, [](const RenderTile* a, const RenderTile* b) {
        const auto& ia = a->getOverscaledTileID().toUnwrapped();
        const auto& ib = b->getOverscaledTileID().toUnwrapped();
        const auto xa = ia.canonical.x + (static_cast<int64_t>(ia.wrap) << ia.canonical.z);
        const auto xb = ib.canonical.x + (static_cast<int64_t>(ib.wrap) << ib.canonical.z);
        return std::tie(xa, ia.canonical.y) < std::tie(xb, ib.canonical.y);
    });
    std::map<std::string, std::size_t> seen;
    std::map<std::string, std::size_t> seenBeds;
    for (const auto* tile : tiles) {
        const auto* bucket = static_cast<const TunnelBucket*>(tile->getBucket(*baseImpl));
        if (!bucket) continue;
        for (const auto& bed : bucket->beds) {
            if (const auto it = seenBeds.find(bed.key); it != seenBeds.end()) {
                out.beds[it->second] = bed;
            } else {
                seenBeds.emplace(bed.key, out.beds.size());
                out.beds.push_back(bed);
            }
        }
        for (const auto& cut : bucket->cuts) {
            if (const auto it = seen.find(cut.key); it != seen.end()) {
                cuts[it->second] = cut;
            } else {
                seen.emplace(cut.key, cuts.size());
                cuts.push_back(cut);
            }
        }
    }
    return out;
}

RenderTunnelLayer::MeshBuffers RenderTunnelLayer::buffersOf(const tunnels::Mesh& mesh) const {
    auto vertices = std::make_shared<gfx::VertexVector<TunnelVertex>>();
    const std::size_t count = mesh.vertexCount();
    std::vector<uint16_t> indices;
    indices.reserve(count);
    for (std::size_t i = 0; i < count; i++) {
        const auto at = [&](const std::vector<double>& values) {
            return std::array<float, 3>{static_cast<float>(values[i * 3]),
                                        static_cast<float>(values[i * 3 + 1]),
                                        static_cast<float>(values[i * 3 + 2])};
        };
        vertices->emplace_back(TunnelVertex{at(mesh.position), at(mesh.normal), at(mesh.color)});
        indices.push_back(static_cast<uint16_t>(i % segmentVertices));
    }
    return {.vertices = std::move(vertices),
            .indices = std::make_shared<gfx::IndexVectorBase>(std::move(indices)),
            .count = count};
}

void RenderTunnelLayer::update(gfx::ShaderRegistry& shaders,
                               gfx::Context& context,
                               const TransformState& state,
                               const std::shared_ptr<UpdateParameters>&,
                               const PaintParameters& parameters,
                               const RenderTree&,
                               UniqueChangeRequestVec& changes) {
    carver = parameters.terrainCarver;
    // Cut into the terrain's ground: nothing without it
    if (!parameters.terrain || !carver) {
        if (!builtKey.empty() || (layerGroup && !layerGroup->empty())) release();
        return;
    }
    if (!layerGroup) {
        auto group = context.createLayerGroup(layerIndex, /*initialCapacity=*/9, getID(), /*renderToTerrain=*/false);
        if (!group) return;
        group->setClearsStencil(true);
        setLayerGroup(std::move(group), changes);
    }
    if (!tweaker) {
        tweaker = std::make_shared<TunnelLayerTweaker>(getID(), evaluatedProperties);
        layerGroup->addLayerTweaker(tweaker);
    }

    const auto [cuts, beds] = served(state);
    std::vector<std::string> keys;
    for (const auto& cut : cuts) keys.push_back(cut.key);
    for (const auto& bed : beds) keys.push_back(bed.key);
    std::ranges::sort(keys);
    std::string key;
    for (const auto& k : keys) key += k + " ";
    const auto centre = state.getLatLng();
    const auto at = Projection::project(centre, int32_t{0});
    const bool close = std::abs(at.x - origin[0]) < tunnels::rebase && std::abs(at.y - origin[1]) < tunnels::rebase;
    const double exaggeration = parameters.terrain->getExaggeration();
    if (stale || !close || key != builtKey || exaggeration != builtExaggeration) {
        stale = false;
        builtKey = key;
        builtExaggeration = exaggeration;
        if (!close) origin = {at.x, at.y};
        built = tunnels::buildTunnels(cuts, origin, exaggeration, impl(baseImpl).colors, beds);
        terrain::TerrainCarver::Carvings carvings;
        for (const auto& [name, footprint] : built.footprints) {
            carvings.emplace_back(name, terrain::cutCarving(footprint));
        }
        carver->set(
            tunnels::carverOwner, std::move(carvings), {.rank = tunnels::carverRank, .focus = true, .widens = false});
        tweaker->setOrigin(origin);
        walls = buffersOf(built.mesh.walls);
        mouth = buffersOf(built.mesh.mouth);
        lid = buffersOf(built.mesh.lid);
        floor = buffersOf(built.mesh.floor);
        bore = buffersOf(built.mesh.bore);
        buildDrawables(shaders, context);
        buildCast(shaders, context);
        exposedKey.reset();
    } else if (layerGroup->empty() && walls.count) {
        // Drawables taken away from outside (the Android emulator's mitigation clears them every frame)
        buildDrawables(shaders, context);
        exposedKey.reset();
    }

    // Where the terrain could not take the carving, the floor shows instead of the ground blurred over it
    std::vector<terrain::Bounds> carved;
    for (const auto& id : parameters.terrain->carvedTiles(tunnels::carvedZoom, carver->getCarvings()->getRevision())) {
        carved.push_back(terrain::tileBounds(id));
    }
    const auto exposed = tunnels::exposedFloors(built.floors, carved);
    std::string nowKey;
    for (const auto& range : exposed) nowKey += std::to_string(range.from) + " ";
    if (nowKey != exposedKey) {
        exposedKey = nowKey;
        buildExposedFloors(context, exposed);
    }
}

void RenderTunnelLayer::buildDrawables(gfx::ShaderRegistry& shaders, gfx::Context& context) {
    removeAllDrawables();
    if (!walls.count) return;
    if (!shader) shader = context.getGenericShader(shaders, "TunnelShader", gfx::ProjectionVariant::Mercator);
    if (!shader) return;

    const std::array<std::pair<const MeshBuffers*, Step>, 8> sequence{{
        {&walls, {"walls", true, tested, noStencil}},
        // Mark each cut's lid, and each mouth apart from it, wherever nothing drawn so far stands in front of them…
        {&lid, {"lid-mark", false, testedReadOnly, mark(lidMark)}},
        {&mouth, {"mouth-mark", false, testedReadOnly, mark(mouthMark)}},
        // …clear the depth there, and set the cut's floor back into it…
        {&lid, {"lid-far", false, farPlane, insideLids}},
        {&mouth, {"mouth-far", false, farPlane, insideLids}},
        {&floor, {"floor-depth", false, tested, insideLids}},
        // …then stand the walls on it, and draw the bore under the ground through its mouth alone
        {&walls, {"walls-inside", true, tested, insideLids}},
        {&bore, {"bore", true, tested, insideMouths}},
    }};
    gfx::DrawPriority priority = 0;
    for (const auto& [mesh, step] : sequence) {
        const auto drawPriority = priority++;
        if (!mesh->count) continue;
        addDrawables(context, *mesh, segments(0, mesh->count, mesh->count), step, drawPriority);
    }
}

void RenderTunnelLayer::buildCast(gfx::ShaderRegistry& shaders, gfx::Context& context) {
    castVersion++;
    if (!castShader) castShader = context.getGenericShader(shaders, "DeckCastShader", gfx::ProjectionVariant::Mercator);
    if (!castGroup) castGroup = context.createLayerGroup(layerIndex, /*initialCapacity=*/4, getID() + "/cast", false);
    if (!castGroup) return;
    castGroup->clearDrawables();
    if (!castShader || !walls.count) return;
    auto attributes = context.createVertexAttributeArray();
    if (const auto& attribute = attributes->set(shaders::idDeckPositionVertexAttribute)) {
        attribute->setSharedRawData(walls.vertices,
                                    static_cast<uint32_t>(offsetof(TunnelVertex, position)),
                                    /*vertexOffset=*/0,
                                    sizeof(TunnelVertex),
                                    gfx::AttributeDataType::Float3);
    }
    // The cast shader's lift, unread for walls that are not lifted
    if (const auto& attribute = attributes->set(shaders::idDeckLiftVertexAttribute)) {
        attribute->setSharedRawData(walls.vertices,
                                    static_cast<uint32_t>(offsetof(TunnelVertex, position) + 2 * sizeof(float)),
                                    /*vertexOffset=*/0,
                                    sizeof(TunnelVertex),
                                    gfx::AttributeDataType::Float);
    }
    auto builder = context.createDrawableBuilder(getID() + "/cast");
    builder->setShader(castShader);
    builder->setIs3D(true);
    builder->setRenderPass(RenderPass::Translucent);
    builder->setEnableStencil(false);
    builder->setCullFaceMode(gfx::CullFaceMode::disabled());
    builder->setEnableColor(false);
    builder->setEnableDepth(true);
    builder->setDepthType(gfx::DepthMaskType::ReadWrite);
    builder->setColorMode(gfx::ColorMode::unblended());
    builder->setVertexAttributes(std::move(attributes));
    builder->setRawVertices({}, walls.count, gfx::AttributeDataType::Float3);
    const auto drawn = segments(0, walls.count, walls.count);
    builder->setSegments(gfx::Triangles(), walls.indices, drawn.data(), drawn.size());
    builder->flush(context);
    for (auto& drawable : builder->clearDrawables()) {
        // As the decks cast
        drawable->setDepthBias(gfx::Drawable::DepthBias{.slope = 1.5f, .constant = 2.0f});
        drawable->setDepthModeOverride(gfx::DepthMode{
            .func = gfx::DepthFunctionType::Less, .mask = gfx::DepthMaskType::ReadWrite, .range = {0, 1}});
        static_cast<LayerGroup&>(*castGroup).addDrawable(std::move(drawable));
    }
}

bool RenderTunnelLayer::hasCasts() const {
    return castGroup && !castGroup->empty();
}

void RenderTunnelLayer::castKey(std::vector<double>& key) const {
    key.insert(key.end(), {static_cast<double>(castVersion), origin[0], origin[1]});
}

void RenderTunnelLayer::drawCast(
    bool sun, RenderOrchestrator& orchestrator, PaintParameters& parameters, const shading::Mat4& toClip, double) {
    if (!sun || !hasCasts()) return;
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
    // Already built at the terrain's exaggeration, and never lifted
    const shaders::DeckCastUBO ubo{.matrix = m, .params = {1, 0, 0, 0}};
    static_cast<LayerGroup&>(*castGroup).visitDrawables([&](gfx::Drawable& drawable) {
        drawable.mutableUniformBuffers().createOrUpdate(shaders::idDeckCastUBO, &ubo, parameters.context);
    });
    castGroup->render(orchestrator, parameters);
}

void RenderTunnelLayer::uploadCasts(gfx::UploadPass& uploadPass) {
    if (castGroup) castGroup->upload(uploadPass);
}

void RenderTunnelLayer::receive(gfx::Context&, const RenderShading& shading) {
    if (!tweaker) return;
    std::array<float, 16> sunLight{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    if (const auto* sun = shading.getSunLight()) {
        mat4 about;
        matrix::identity(about);
        matrix::translate(about, about, origin[0], origin[1], 0);
        mat4 light;
        std::copy(sun->light.begin(), sun->light.end(), light.begin());
        matrix::multiply(light, light, about);
        sunLight = util::cast<float>(light);
    }
    tweaker->setShading(shading.getUniformBuffer(true), shading.getSunTexture(), sunLight);
}

void RenderTunnelLayer::buildExposedFloors(gfx::Context& context, const std::vector<tunnels::FloorRange>& ranges) {
    const std::string name = getID() + "/" + exposedFloorsStep.name;
    stats.drawablesRemoved += static_cast<LayerGroup&>(*layerGroup).removeDrawablesIf([&](gfx::Drawable& drawable) {
        return drawable.getName() == name;
    });
    if (!shader || ranges.empty() || !floor.count) return;
    std::vector<SegmentBase> drawn;
    for (const auto& range : ranges) {
        for (auto& segment : segments(range.from, range.to, floor.count)) drawn.push_back(std::move(segment));
    }
    // Last, and as the web draws it: still under the bore's stencil test
    addDrawables(context, floor, drawn, exposedFloorsStep, 8);
}

void RenderTunnelLayer::addDrawables(gfx::Context& context,
                                     const MeshBuffers& mesh,
                                     const std::vector<SegmentBase>& drawn,
                                     const Step& step,
                                     gfx::DrawPriority priority) {
    auto builder = context.createDrawableBuilder(getID() + "/" + step.name);
    builder->setShader(shader);
    builder->setRenderPass(RenderPass::Translucent);
    builder->setIs3D(true);
    builder->setEnableDepth(true);
    builder->setDepthType(gfx::DepthMaskType::ReadWrite);
    builder->setEnableStencil(false);
    builder->setEnableColor(step.color);
    builder->setColorMode(gfx::ColorMode::unblended());
    builder->setCullFaceMode(gfx::CullFaceMode::disabled());
    builder->setDrawPriority(priority);
    auto attributes = context.createVertexAttributeArray();
    for (const auto& [id, offset] : {std::pair{idTunnelPosVertexAttribute, offsetof(TunnelVertex, position)},
                                     std::pair{idTunnelNormalVertexAttribute, offsetof(TunnelVertex, normal)},
                                     std::pair{idTunnelColorVertexAttribute, offsetof(TunnelVertex, color)}}) {
        if (const auto& attribute = attributes->set(id)) {
            attribute->setSharedRawData(mesh.vertices,
                                        static_cast<uint32_t>(offset),
                                        /*vertexOffset=*/0,
                                        sizeof(TunnelVertex),
                                        gfx::AttributeDataType::Float3);
        }
    }
    builder->setVertexAttributes(std::move(attributes));
    builder->setRawVertices({}, mesh.count, gfx::AttributeDataType::Float3);
    builder->setSegments(gfx::Triangles(), mesh.indices, drawn.data(), drawn.size());
    builder->flush(context);
    for (auto& drawable : builder->clearDrawables()) {
        drawable->setDepthModeOverride(step.depth);
        drawable->setStencilModeOverride(step.stencil);
        static_cast<LayerGroup&>(*layerGroup).addDrawable(std::move(drawable));
        ++stats.drawablesAdded;
    }
}

} // namespace mln
