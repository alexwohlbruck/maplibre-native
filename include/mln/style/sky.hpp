#pragma once

#include <mln/style/property_value.hpp>
#include <mln/util/color.hpp>

namespace mln {
namespace style {

/// The style's `sky`, the part drawn in Mercator: the gradient above the horizon (GL JS's sky shader), and `fog-color`
/// below it wherever the map draws nothing. The fog's blends and the atmosphere are not drawn; the apps haze the
/// terrain into `fog-color` with Map::setTerrainHaze.
struct Sky {
    PropertyValue<Color> skyColor;
    PropertyValue<Color> horizonColor;
    PropertyValue<Color> fogColor;
    PropertyValue<float> skyHorizonBlend;

    struct Evaluated {
        Color skyColor;
        Color horizonColor;
        Color fogColor;
        float skyHorizonBlend;
        bool operator==(const Evaluated&) const = default;
    };
    /// The properties at `zoom`, the spec's defaults for those left out
    Evaluated evaluate(float zoom) const;

    bool operator==(const Sky&) const = default;
};

} // namespace style
} // namespace mln
