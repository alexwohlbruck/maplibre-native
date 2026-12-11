#pragma once

#include <mln/tiles3d/geodesy.hpp>
#include <mln/util/image.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mln {
namespace tiles3d {

struct MeshVertex {
    std::array<float, 3> position; // metres east, south and up (ellipsoid height) of the anchor
    std::array<float, 2> uv;
};
static_assert(sizeof(MeshVertex) == 5 * 4);

/// The highest surface over a grid of points across a tile: what a ray cast straight down meets there.
struct HeightGrid {
    static constexpr int size = 32;
    double west = 0, south = 0, east = 0, north = 0; // Mercator
    std::vector<float> heights; // NaN where the tile has no surface

    std::optional<double> at(double x, double y) const;
};

/// One tile's glTF content, ready to upload: every primitive in runs a 16-bit index reaches.
struct MeshContent {
    struct Part {
        std::vector<MeshVertex> vertices;
        std::vector<uint16_t> indices;
        int image = -1;
        std::array<float, 4> color{1, 1, 1, 1};
    };
    /// Mercator x, y of the anchor, and its Mercator units per metre
    double x = 0, y = 0, perMetre = 0;
    std::vector<Part> parts;
    std::vector<std::shared_ptr<PremultipliedImage>> images;
    /// The glTF's `asset.copyright`, split at `;`
    std::vector<std::string> credits;
    HeightGrid ground;
    std::size_t bytes = 0;
};

/// A glTF binary of a 3D tile with `transform` (ECEF), anchored at `anchor`: node transforms, the y-up to z-up
/// correction and `CESIUM_RTC` applied, `KHR_draco_mesh_compression` decoded, `POSITION`, `TEXCOORD_0` and the
/// base colour texture and factor of triangle primitives. Throws `std::runtime_error` on anything else it cannot read.
std::shared_ptr<MeshContent> parseGlbContent(std::string_view bytes, const Mat4& transform, const Geodetic& anchor);

std::vector<std::string> splitCredits(std::string_view copyright);

} // namespace tiles3d
} // namespace mln
