#pragma once

#include <mln/gfx/drawable_data.hpp>
#include <mln/geometry/line_atlas.hpp>
#include <mln/shaders/line_layer_ubo.hpp>

#include <memory>
#include <optional>

namespace mln {

namespace gfx {

class LineDrawableData : public DrawableData {
public:
    LineDrawableData(LinePatternCap linePatternCap_)
        : linePatternCap(linePatternCap_) {}

    LinePatternCap linePatternCap;
    /// Set for a line drawn off the terrain: which of its passes this drawable is
    std::optional<shaders::LineElevationPass> elevationPass;
    /// The pass drawing the parts 3D features hide, at `line-occlusion-opacity`
    bool occluded = false;
};

using UniqueLineDrawableData = std::unique_ptr<LineDrawableData>;

} // namespace gfx
} // namespace mln
