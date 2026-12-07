#pragma once

#include <mln/util/color.hpp>
#include <mln/util/geo.hpp>

#include <cstdint>
#include <optional>

namespace mln {

/// The low-poly vehicles the navigation puck can be (the web's `VehicleModel`).
enum class VehicleModel : uint8_t {
    Hatchback,
    Suv,
    Pickup,
    Bike,
};

/// The navigation puck drawn as a 3D vehicle (`Map::setVehiclePuck`), the web's guidance `VehicleLayer`: the model
/// painted `color`, standing at `position` facing `bearing`, with a soft shadow under it, drawn over every layer.
/// Setting it again with a new pose redraws the map once; nothing redraws while it holds still.
struct VehiclePuck {
    VehicleModel model = VehicleModel::Hatchback;
    /// The paint, in sRGB (the web's vehicle colour hex).
    Color color{0.0f, 122.0f / 255, 1.0f, 1.0f};
    LatLng position;
    /// Degrees clockwise from north.
    double bearing = 0;
    /// Metres above sea level, on the terrain's datum. Unset stands the puck on the drawn ground (the terrain at
    /// `position`, or 0 without terrain) plus `lift`.
    std::optional<double> elevation;
    /// Metres above the ground when `elevation` is unset: the route's height over a bridge deck (the web's
    /// `deckLiftAt`).
    double lift = 0;

    bool operator==(const VehiclePuck&) const = default;
};

} // namespace mln
