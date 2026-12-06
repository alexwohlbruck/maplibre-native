#pragma once

#include <mln/util/image.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>

namespace mln {

/// What the globe sky draws around and over the planet (`Map::setGlobeSky`): space, the sun, stars and the Milky
/// Way, the atmosphere's halo and daylight haze, and, with `lighting`, the night side with its city lights.
struct GlobeSkyOptions {
    /// The satellite or hybrid basemap: darker nights, the moon, ocean glint and the cloud cover.
    bool satellite = false;
    /// Leaves the space around the globe to whatever is behind the map (the web's engraved standard theme).
    bool hidden = false;
    /// Lights the planet by the sun: the app's Day & Night layer is on.
    bool lighting = false;
    /// Draws the cloud cover on a basemap other than satellite.
    bool clouds = false;
    /// The instant the sun, moon and stars are placed for; unset is now, read each time the map redraws.
    std::optional<std::chrono::system_clock::time_point> time;

    bool operator==(const GlobeSkyOptions&) const = default;
};

/// The images the globe sky samples (`Map::setGlobeSkyImage`), the web's `assets/map-globe` files. All are
/// equirectangular with north at the top; the single-channel ones are read from red.
enum class GlobeSkyImage : uint8_t {
    NightLights,   ///< night-lights.webp, single channel, longitude −180° at the left
    MilkyWay,      ///< milky-way.webp, galactic coordinates, the Galactic Centre in the middle
    Transmittance, ///< transmittance.png, the 256 × 64 sunlight transmission lookup
    Clouds,        ///< clouds.webp, single channel
    OceanMask,     ///< ocean-mask.webp, single channel, white is ocean
    Moon,          ///< moon.webp, the near side centred
};

inline constexpr std::size_t globeSkyImageCount = 6;

/// The images handed to the map so far; each new one replaces the slot and bumps its revision.
struct GlobeSkyImages {
    std::array<std::shared_ptr<const PremultipliedImage>, globeSkyImageCount> images;
    std::array<uint32_t, globeSkyImageCount> revisions{};
};

} // namespace mln
