#include <mln/terrain/fine_terrain.hpp>

#include <cmath>

namespace mln {
namespace terrain {

Heights upsample(const Heights& ancestor, uint8_t depth, uint32_t x, uint32_t y, int32_t size) {
    const double n = std::exp2(depth);
    Heights out{.size = size, .data = std::vector<float>(static_cast<size_t>(size) * size)};
    for (int32_t py = 0; py < size; py++) {
        for (int32_t px = 0; px < size; px++) {
            out.data[static_cast<size_t>(py) * size + px] = static_cast<float>(sampleHeights(
                ancestor, (x + static_cast<double>(px) / size) / n, (y + static_cast<double>(py) / size) / n));
        }
    }
    return out;
}

PremultipliedImage encodeHeights(const Heights& heights, Tileset::RasterEncoding encoding) {
    const auto size = static_cast<uint32_t>(heights.size);
    PremultipliedImage image({size, size});
    uint8_t* rgba = image.data.get();
    // Mapbox Terrain-RGB's unpack vector, for packDEM
    constexpr std::array<float, 4> mapbox{{6553.6f, 25.6f, 0.1f, 10000.0f}};
    for (size_t i = 0; i < heights.data.size(); i++) {
        if (encoding == Tileset::RasterEncoding::Terrarium) {
            const double v = heights.data[i] + 32768.0;
            const double whole = std::floor(v);
            const auto w = static_cast<int32_t>(whole);
            rgba[i * 4] = static_cast<uint8_t>(w >> 8);
            rgba[i * 4 + 1] = static_cast<uint8_t>(w & 255);
            rgba[i * 4 + 2] = static_cast<uint8_t>(std::floor((v - whole) * 256));
        } else {
            const auto rgb = packDEM(heights.data[i], mapbox);
            rgba[i * 4] = rgb[0];
            rgba[i * 4 + 1] = rgb[1];
            rgba[i * 4 + 2] = rgb[2];
        }
        rgba[i * 4 + 3] = 255;
    }
    return image;
}

CanonicalTileID fineTileAncestor(const CanonicalTileID& id, uint8_t sourceMaxZoom) {
    return id.z <= sourceMaxZoom ? id : id.scaledTo(sourceMaxZoom);
}

} // namespace terrain
} // namespace mln
