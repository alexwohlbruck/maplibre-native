#pragma once

#include <mln/util/image.hpp>
#include <mln/util/tileset.hpp>

#include <array>
#include <cstdint>
#include <vector>

namespace mln {
namespace terrain {

/// A DEM tile's heights in metres, `size` a side, row-major
struct Heights {
    int32_t size;
    std::vector<float> data;
};

/// Metres from a DEM tile's pixels
Heights decodeHeights(const PremultipliedImage&, Tileset::RasterEncoding);

/// Bilinear height at a position within a tile, `u` and `v` from 0 to 1, each pixel's value at its top-left corner as
/// the terrain reads it
double sampleHeights(const Heights&, double u, double v);

/// A height packed into a pixel's red, green and blue for an unpack vector (GL JS's `packDEMData`)
std::array<uint8_t, 3> packDEM(double metres, const std::array<float, 4>& unpack);

} // namespace terrain
} // namespace mln
