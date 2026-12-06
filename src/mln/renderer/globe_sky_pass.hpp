#pragma once

#include <mln/globe/globe_sky_math.hpp>
#include <mln/gfx/context.hpp>
#include <mln/gfx/texture2d.hpp>
#include <mln/map/globe_sky.hpp>
#include <mln/renderer/layer_group.hpp>
#include <mln/shaders/shader_program_base.hpp>
#include <mln/util/chrono.hpp>

#include <array>
#include <optional>

namespace mln {

namespace gfx {
class Context;
class ShaderRegistry;
class UploadPass;
} // namespace gfx

class TransformState;
class UpdateParameters;

/// The web's GlobeSky custom layer: one full-view triangle drawn over every style layer while the map is a globe
/// below zoom 6 (Map::setGlobeSky).
class GlobeSkyPass {
public:
    void update(gfx::ShaderRegistry&, gfx::Context&, const TransformState&, const UpdateParameters&);
    /// Uploads the drawable; the images go up in `update`.
    void upload(gfx::UploadPass&);

    /// The group to draw after every layer, or null when the sky draws nothing this frame.
    LayerGroupBase* getLayerGroup() const { return drawing ? layerGroup.get() : nullptr; }
    /// Whether the exposure or an image fade is still moving, so the map must draw again.
    bool needsRepaint() const { return animating; }

private:
    struct Slot {
        gfx::Texture2DPtr texture;
        std::shared_ptr<const PremultipliedImage> pending;
        uint32_t revision = 0;
        bool uploaded = false;
        std::optional<TimePoint> loadedAt;
    };

    float blend(Slot&, TimePoint now, bool still);

    LayerGroupPtr layerGroup;
    gfx::ShaderProgramBasePtr shader;
    gfx::Texture2DPtr placeholder;
    std::array<Slot, globeSkyImageCount> slots;
    globe::Exposure exposure;
    bool drawing = false;
    bool animating = false;
};

} // namespace mln
