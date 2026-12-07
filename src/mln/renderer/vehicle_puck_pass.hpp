#pragma once

#include <mln/map/vehicle_puck.hpp>
#include <mln/renderer/layer_group.hpp>
#include <mln/shaders/shader_program_base.hpp>

#include <optional>

namespace mln {

namespace gfx {
class Context;
class Drawable;
class ShaderRegistry;
class UploadPass;
} // namespace gfx

class RenderTerrain;
class TransformState;
class UpdateParameters;

/// The web's guidance VehicleLayer (Map::setVehiclePuck): the navigation puck as a 3D vehicle with a soft shadow,
/// drawn over every layer. The shadow goes on without depth; the model's silhouette then pushes the depth buffer back
/// to the far end of the 3D range, so overpasses and buildings never hide it while it still hides its own far side.
class VehiclePuckPass {
public:
    void update(gfx::ShaderRegistry&, gfx::Context&, const TransformState&, const UpdateParameters&, const RenderTerrain*);
    void upload(gfx::UploadPass&);

    /// The group to draw after every layer, or null when there is no puck this frame.
    LayerGroupBase* getLayerGroup() const { return drawing ? layerGroup.get() : nullptr; }

private:
    void build(gfx::Context&, VehicleModel);

    LayerGroupPtr layerGroup;
    gfx::ShaderProgramBasePtr shader;
    std::optional<VehicleModel> built;
    gfx::Drawable* shadow = nullptr;
    gfx::Drawable* punch = nullptr;
    gfx::Drawable* model = nullptr;
    bool drawing = false;
};

} // namespace mln
