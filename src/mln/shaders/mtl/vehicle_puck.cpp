#include <mln/shaders/mtl/vehicle_puck.hpp>
#include <mln/shaders/shader_defines.hpp>

namespace mln {
namespace shaders {

using VehiclePuckShaderSource = ShaderSource<BuiltIn::VehiclePuckShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 4> VehiclePuckShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Float3, vehiclePuckUBOCount + 0, idVehiclePuckPositionVertexAttribute},
    AttributeInfo{1, gfx::AttributeDataType::Float3, vehiclePuckUBOCount + 0, idVehiclePuckNormalVertexAttribute},
    AttributeInfo{2, gfx::AttributeDataType::Float3, vehiclePuckUBOCount + 0, idVehiclePuckColorVertexAttribute},
    AttributeInfo{3, gfx::AttributeDataType::Float, vehiclePuckUBOCount + 0, idVehiclePuckPaintVertexAttribute},
};

} // namespace shaders
} // namespace mln
