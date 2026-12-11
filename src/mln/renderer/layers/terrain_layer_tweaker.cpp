#include <mln/renderer/layers/terrain_layer_tweaker.hpp>

#include <mln/gfx/context.hpp>
#include <mln/gfx/drawable.hpp>
#include <mln/math/angles.hpp>
#include <mln/renderer/layer_group.hpp>
#include <mln/renderer/paint_parameters.hpp>
#include <mln/renderer/buckets/fill_extrusion_bucket.hpp>
#include <mln/renderer/render_shading.hpp>
#include <mln/renderer/render_terrain.hpp>
#include <mln/shading/terrain_relief.hpp>
#include <mln/shaders/terrain_layer_ubo.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/util/constants.hpp>
#include <mln/util/convert.hpp>
#include <mln/util/mat4.hpp>
#include <mln/util/logging.hpp>

#include <algorithm>
#include <cmath>

namespace mln {

using namespace shaders;

namespace {
constexpr std::array<float, 16> identity = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
} // namespace

void TerrainLayerTweaker::execute(LayerGroupBase& layerGroup, const PaintParameters& parameters) {
    if (layerGroup.empty() || !terrain) {
        return;
    }

    auto& context = parameters.context;

#if defined(DEBUG)
    const auto label = layerGroup.getName() + "-update-uniforms";
    const auto debugGroup = parameters.encoder->createDebugGroup(label.c_str());
#endif

    // Get terrain properties; per the style spec, exaggeration is applied as-is
    // (default 1.0 renders true-scale elevation)
    const float exaggeration = terrain->getExaggeration();

    // Skirt depth (u_ele_delta): the shader drops the mesh's skirt vertices by
    // this many metres into a curtain that hides the cracks between neighbouring
    // tiles at different zoom levels. ~1/5 of the tile's world width at this zoom,
    // matching maplibre-gl-js Terrain.getSkirtLength().
    const auto zoom = std::max(parameters.state.getZoom(), 0.0);
    const float elevationOffset = static_cast<float>(util::M2PI * util::EARTH_RADIUS_M / std::pow(2.0, zoom) / 5.0);

    const RenderTerrain::Haze haze = terrain->getHaze(parameters.state);
    // Toward the horizon the ground hazes into the map's haze color (GL JS: the sky's fog-color), clear until one is
    // set
    const Color& horizonHaze = terrain->getHazeColor();

    // Populate layer-level UBO with terrain properties
    auto& layerUniforms = layerGroup.mutableUniformBuffers();
    const TerrainEvaluatedPropsUBO propsUBO = {
        .unpack = terrain->getDEMUnpackVector(),
        .exaggeration = exaggeration,
        .elevation_offset = elevationOffset,
        .pad1 = 0.0f,
        .pad2 = 0.0f,
        .haze_color = {haze.color.r, haze.color.g, haze.color.b, haze.color.a},
        .haze_ramp = haze.ramp,
        .pad3 = 0.0f,
        .pad4 = 0.0f,
        .horizon_haze_color = {horizonHaze.r, horizonHaze.g, horizonHaze.b, horizonHaze.a},
        .backdrop = {terrain->getBackdrop().r,
                     terrain->getBackdrop().g,
                     terrain->getBackdrop().b,
                     terrain->getBackdrop().a}};
    layerUniforms.createOrUpdate(idTerrainEvaluatedPropsUBO, &propsUBO, context);
    // The shading laid over the drape
    const RenderShading* renderShading = parameters.shading;
    if (renderShading) {
        layerUniforms.set(idTerrainShadingUBO, renderShading->getUniformBuffer(false));
    }

    // Soften relief at close street zooms where carved bridge beds and 3D geometry dominate.
    const float streetFade =
        1.0f - 0.65f * static_cast<float>(std::clamp((zoom - 15.5) / 2.0, 0.0, 1.0));
    const float reliefStrength = terrain->getImpl()->shading * streetFade;
    const auto lightPosition = FillExtrusionBucket::lightPosition(parameters.evaluatedLight, parameters.state);
    const float lightIntensity = FillExtrusionBucket::lightIntensity(parameters.evaluatedLight);

#if MLN_UBO_CONSOLIDATION
    int i = 0;
    std::vector<TerrainDrawableUBO> drawableUBOVector(layerGroup.getDrawableCount());
#endif

    // Visit each drawable to populate per-drawable UBOs
    visitLayerGroupDrawables(layerGroup, [&](gfx::Drawable& drawable) {
        if (!drawable.getTileID()) {
            return;
        }

        const UnwrappedTileID tileID = drawable.getTileID()->toUnwrapped();
        const auto relief = shading::terrainRelief(
            lightPosition, lightIntensity, reliefStrength, tileID.canonical.z, tileID.canonical.y);

        // Calculate transformation matrix for this terrain tile
        // This uses the same matrix calculation as other layers. The metres->world
        // pixels elevation scale (pixelsPerMeter) is baked into the projection matrix
        // in TransformState::getProjMatrix, so it applies here and to the elevated
        // symbol / circle layers consistently, matching maplibre-gl-js.
        mat4 matrix = parameters.matrixForTile(tileID);

#if !MLN_RENDER_BACKEND_OPENGL
        // matrixForTile builds a GL-convention projection (clip z in [-1, 1]); Vulkan,
        // Metal and WebGPU clip to [0, 1]. Remap clip z from [-1, 1] to [0, 1] the usual
        // way, z' = (z + w) / 2, so terrain that projects into the near half of the GL
        // clip volume (z < 0) is not clipped away on those backends. Matches
        // LayerTweaker::getTileMatrix and clipMatrixForTile, which remap the draped / RTT
        // matrices for the same reason. Monotonic, so skirt-vs-surface depth ordering and
        // the packed depth texture used for symbol occlusion are preserved; GL unchanged.
        matrix::remapClipZToUnitRange(matrix);
#endif

#if !MLN_UBO_CONSOLIDATION
        auto& drawableUniforms = drawable.mutableUniformBuffers();
#endif

#if MLN_UBO_CONSOLIDATION
        drawableUBOVector[i] = {
#else
        const TerrainDrawableUBO drawableUBO = {
#endif
            .matrix = util::cast<float>(matrix),
            .dem_coords = terrain->getDrawableDemCoords(*drawable.getTileID()),
            .skirt_edges = terrain->getDrawableSkirtEdges(*drawable.getTileID()),
            .relief_unit_metres = relief.scale[0],
            .relief_intensity = relief.scale[1],
            .pad1 = 0.0f,
            .relief = relief.light,
            .sun_matrix = renderShading ? renderShading->sunMatrix(*drawable.getTileID()) : identity,
            .occlusion_matrix = renderShading ? renderShading->occlusionMatrix(*drawable.getTileID()) : identity
        };
        if (renderShading) {
            drawable.setTexture(renderShading->getSunTexture(), idTerrainSunShadowTexture);
            drawable.setTexture(renderShading->getOcclusionTexture(), idTerrainOcclusionTexture);
            drawable.setTexture(renderShading->getLightsTexture(), idTerrainLightsTexture);
        }

#if !MLN_UBO_CONSOLIDATION
        drawableUniforms.createOrUpdate(idTerrainDrawableUBO, &drawableUBO, context);
#endif

#if MLN_UBO_CONSOLIDATION
        drawable.setUBOIndex(i++);
#endif
    });

#if MLN_UBO_CONSOLIDATION
    const size_t drawableUBOVectorSize = sizeof(TerrainDrawableUBO) * drawableUBOVector.size();
    if (!drawableUniformBuffer || drawableUniformBuffer->getSize() < drawableUBOVectorSize) {
        drawableUniformBuffer = context.createUniformBuffer(
            drawableUBOVector.data(), drawableUBOVectorSize, false, true);
    } else {
        drawableUniformBuffer->update(drawableUBOVector.data(), drawableUBOVectorSize);
    }

    layerUniforms.set(idTerrainDrawableUBO, drawableUniformBuffer);
#endif
}

} // namespace mln
