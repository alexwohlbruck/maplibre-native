#pragma once

#include <mln/renderer/layer_group.hpp>
#include <mln/shaders/shader_program_base.hpp>
#include <mln/shaders/sky_ubo.hpp>

#include <optional>

namespace mln {

namespace gfx {
class Context;
class ShaderRegistry;
class UploadPass;
} // namespace gfx

class TransformState;
class UpdateParameters;

/// GL JS's sky in Mercator: the style's `sky` gradient above the horizon and its fog below, drawn first so the map
/// covers it
class SkyPass {
public:
    void update(gfx::ShaderRegistry&, gfx::Context&, const TransformState&, const UpdateParameters&);
    void upload(gfx::UploadPass&);

    /// The group to draw before every layer, or null when there is no sky this frame
    LayerGroupBase* getLayerGroup() const { return drawing ? layerGroup.get() : nullptr; }

    /// The sky's uniforms for a view and the style's sky at its zoom: GL JS's `skyUniformValues`
    static shaders::SkyDrawableUBO uniformsFor(const TransformState&, float pixelRatio, const Color& skyColor,
                                               const Color& horizonColor, const Color& fogColor,
                                               float skyHorizonBlend);

private:
    LayerGroupPtr layerGroup;
    gfx::ShaderProgramBasePtr shader;
    bool drawing = false;
};

} // namespace mln
