#pragma once

#include <memory>
#include <array>

namespace mln {

class PaintParameters;

namespace style {

/**
 * Parameters that define the current camera position for a
 * `CustomLayerHost::render()` function.
 */
struct CustomLayerRenderParameters {
    double width;
    double height;
    double latitude;
    double longitude;
    double zoom;
    double bearing;
    double pitch;
    double fieldOfView;

    /// Standard projection matrix (nearZ = 1 tile unit).
    /// Use this for 2D/flat custom geometry.
    std::array<double, 16> projectionMatrix;

    /// A 4×4 matrix representing the map view’s current near clip projection state.
    std::array<double, 16> nearClippedProjectionMatrix;

    /// The 3D terrain's exaggeration, or 0 when terrain is off.
    double terrainExaggeration = 0;

    /// The depth range the map draws its 3D layers in, for 3D geometry that shares the depth buffer with them:
    /// [0, 1] under terrain, otherwise narrower the more layers the style has.
    std::array<float, 2> depthRangeFor3D = {0, 1};

    CustomLayerRenderParameters(const PaintParameters&);
};

} // namespace style
} // namespace mln
