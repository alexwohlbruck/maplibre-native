#pragma once

#include <optional>
#include <string>

namespace mln {
namespace objects {

/// One object read out of a tile, in the units the shader wants (the web's `ObjectInstance`).
struct ObjectInstance {
    double lng = 0;
    double lat = 0;
    /// Metres.
    double height = 0;
    /// Metres per model unit across: the height, to keep the model's proportions.
    double spread = 0;
    /// Metres across, where it was measured; overrides `spread` using the model's own width.
    std::optional<double> width;
    /// Metres along the model's x, stretching it to span a segment.
    std::optional<double> length;
    /// Radians.
    double heading = 0;
    /// Multiplier on the model's own colours.
    double shade = 1;
    /// How far toward each role's alternate colour, or along its season's stops, 0-1.
    double tint = 0;
    std::string model;
    /// Follow the ground along `length`, and `across` metres the other way, rather than standing level at one height.
    bool conform = false;
    double conformAcross = 0;
    /// Metres the +x end of `length` stands above the other, on top of any slope in the ground.
    double rise = 0;
};

} // namespace objects
} // namespace mln
