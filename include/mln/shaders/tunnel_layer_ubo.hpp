#pragma once

#include <mln/shaders/layer_ubo.hpp>

namespace mln {
namespace shaders {

struct alignas(16) TunnelDrawableUBO {
    /*  0 */ std::array<float, 4 * 4> matrix;
    /// The style light's direction, normalised, in xyz
    /* 64 */ std::array<float, 4> light;
    /// From mercator units about the tunnels' origin into the sun's clip space; identity without the sun's map
    /* 80 */ std::array<float, 4 * 4> sun_light;
    /* 144 */
};
static_assert(sizeof(TunnelDrawableUBO) == 9 * 16);

} // namespace shaders
} // namespace mln
