#pragma once

#include <mln/map/vehicle_puck.hpp>

#include <array>
#include <cstddef>
#include <vector>

namespace mln {
namespace vehicle {

/// Floats per vertex: position, normal, colour, and whether the colour is the paint (the web's `VERTEX_FLOATS`).
inline constexpr std::size_t vertexFloats = 10;

/// A vehicle's triangles in metres, x to the right, y forward, z up, wheels on z = 0 (the web's `VehicleMesh`).
struct VehicleMesh {
    std::vector<float> vertices;
    std::size_t count = 0;
    double length = 0;
    double width = 0;
};

/// The model's mesh, generated once and kept (the web's `vehicleMesh`).
const VehicleMesh& vehicleMesh(VehicleModel);

/// How many times life size to draw a model of `length` metres at `zoom` and latitude `lat` (the web's
/// `vehicleScale`): a steady size on screen, never smaller than life and never past 10 times.
double vehicleScale(VehicleModel, double length, double zoom, double lat);

/// An sRGB channel in 0–1, linear (the web's `hexToLinear`, per channel).
double srgbToLinear(double channel);

/// The web's mercator units per metre for the puck's frame, from the mean-radius circumference.
double perMetre(double lat);

} // namespace vehicle
} // namespace mln
