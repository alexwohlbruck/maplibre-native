#pragma once

#include <mln/shaders/layer_ubo.hpp>

namespace mln {
namespace shaders {

struct alignas(16) TunnelDrawableUBO {
    /*  0 */ std::array<float, 4 * 4> matrix;
    /// The style light's direction, normalised, in xyz
    /* 64 */ std::array<float, 4> light;
    /* 80 */
};
static_assert(sizeof(TunnelDrawableUBO) == 5 * 16);

} // namespace shaders
} // namespace mln
