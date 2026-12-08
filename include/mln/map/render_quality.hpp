#pragma once

#include <cstdint>

namespace mln {

/// How much the map spends on its costliest drawing (`Map::setRenderQuality`). `High`, the default, draws as the web
/// app does; the apps choose the others for a low-end device, Low Power Mode or battery saver. Labels, roads and the
/// shape of the ground are the same in every tier.
enum class RenderQuality : uint8_t {
    /// Everything: 2048 px sun shadows (or the shading's own size), ground occlusion, 16 full-size terrain drapes
    /// nearest the camera, the near object models out to 850 px, landmarks' detailed models from their own zoom.
    High,
    /// Sun shadows at most 1024 px; 8 full-size drapes; near object models out to 500 px; landmarks' detailed models
    /// half a zoom level later.
    Balanced,
    /// No sun shadows or ground occlusion (the walls keep their lighting); every drape half size; far object models
    /// only; no detailed landmark models.
    Battery,
};

} // namespace mln
