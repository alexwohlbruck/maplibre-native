#include <mln/renderer/layers/tunnel_layer_tweaker.hpp>

#include <mln/renderer/layer_group.hpp>
#include <mln/renderer/paint_parameters.hpp>
#include <mln/renderer/render_light.hpp>
#include <mln/style/light_impl.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/shaders/tunnel_layer_ubo.hpp>
#include <mln/style/types.hpp>
#include <mln/util/constants.hpp>
#include <mln/util/convert.hpp>
#include <mln/util/mat4.hpp>
#include <mln/util/math.hpp>

#include <cmath>

namespace mln {

using namespace shaders;

namespace {

/// The style's light as GL JS lights buildings and the terrain with it: x east, y south, z up, turned with the camera
/// when it is anchored to the viewport; normalised
std::array<float, 4> lightDirection(const EvaluatedLight& light, const TransformState& state) {
    auto [x, y, z] = light.get<style::LightPosition>().getCartesian();
    if (light.get<style::LightAnchor>() == style::LightAnchorType::Viewport) {
        // The map's bearing in GL JS's sense
        const double th = -state.getBearing();
        const double rx = x * std::cos(th) - y * std::sin(th);
        const double ry = x * std::sin(th) + y * std::cos(th);
        x = static_cast<float>(rx);
        y = static_cast<float>(ry);
    }
    const float length = std::hypot(x, y, z);
    const float l = length != 0 ? length : 1;
    return {x / l, y / l, z / l, 0};
}

} // namespace

void TunnelLayerTweaker::execute(LayerGroupBase& layerGroup, const PaintParameters& parameters) {
    if (layerGroup.empty()) {
        return;
    }
    const auto& state = parameters.state;
    const double worldSize = util::tileSize_D * state.getScale();
    // Heights are in mercator units, as the meshes' positions; the projection takes metres at the centre's latitude
    const double metresPerUnit = std::cos(util::deg2rad(state.getLatLng().latitude())) * util::M2PI *
                                 util::EARTH_RADIUS_M;
    mat4 matrix;
    matrix::identity(matrix);
    matrix::translate(matrix, matrix, origin[0] * worldSize, origin[1] * worldSize, 0);
    matrix::scale(matrix, matrix, worldSize, worldSize, metresPerUnit);
    matrix::multiply(matrix, parameters.transformParams.projMatrix, matrix);
#if !MLN_RENDER_BACKEND_OPENGL
    // As the terrain mesh is projected on these backends (TerrainLayerTweaker)
    matrix::remapClipZToUnitRange(matrix);
#endif
    const TunnelDrawableUBO drawableUBO{.matrix = util::cast<float>(matrix),
                                        .light = lightDirection(parameters.evaluatedLight, state),
                                        .sun_light = sunLight};
    visitLayerGroupDrawables(layerGroup, [&](gfx::Drawable& drawable) {
        drawable.mutableUniformBuffers().createOrUpdate(idTunnelDrawableUBO, &drawableUBO, parameters.context);
        drawable.mutableUniformBuffers().set(idTunnelShadingUBO, shadingUBO);
        drawable.setTexture(sunTexture, idTunnelSunShadowTexture);
    });
}

} // namespace mln
