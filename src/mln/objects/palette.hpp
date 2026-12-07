#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mln {
namespace objects {

enum class ObjectFlavor : uint8_t {
    Light,
    Dark,
};

using RGB = std::array<float, 3>;

/// Role colours for a flavor, the web's `OBJECT_PALETTE`; leafy roles take their colour from the season ramps.
std::optional<RGB> paletteColor(ObjectFlavor, std::string_view role);

/// Steps a ramp is resampled to, and colours each step spreads its plants across (the web's `RAMP`, `STOPS`).
inline constexpr int rampSteps = 48;
inline constexpr int rampStops = 6;

/// How far either side of the date a plant's own season may run, as a share of the year.
inline constexpr double phaseSpread = 13.0 / 365;
/// High summer, where plants that do not follow the seasons stay.
inline constexpr double midsummer = 182.0 / 365;

/// Every leafy role's year, `rampStops` rows of `rampSteps` steps, rgb and the share of leaf on (the web's
/// `seasonRamps`). Roles in the web's order, which is the order of their rows in the ramp texture.
struct SeasonRamps {
    std::vector<std::string> roles;
    /// `roles.size() * rampStops` rows of `rampSteps` RGBA texels, row-major
    std::vector<float> texels;

    /// A role's first row, or -1 for a role without a year
    int rowOf(std::string_view role) const;
    /// A plant's colour and leaf at a point in the year, `tint` 0-1 along the stops (the web's `rampAt`)
    std::pair<RGB, float> at(std::string_view role, double year, double tint = 0) const;
};

const SeasonRamps& seasonRamps(ObjectFlavor, bool seasonal);

/// Where the plants' year stands on a day, 0-1 from January 1st in the north, a half-year on in the south.
double yearAt(int dayOfYear, double latitude);

/// A plant's own offset into the season, from the hashes it already carries; mirrored in the shader.
double phaseOf(double tint, double shade);
double plantYear(double year, double phase);

/// A deciduous model's bare branches and the role whose leaf decides whether they show.
struct Deciduous {
    std::string bare;
    std::string role;
};
const Deciduous* deciduousOf(std::string_view model);

} // namespace objects
} // namespace mln
