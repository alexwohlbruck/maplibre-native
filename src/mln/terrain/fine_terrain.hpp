#pragma once

#include <mln/terrain/heights.hpp>
#include <mln/tile/tile_id.hpp>

namespace mln {
namespace terrain {

/// A tile's heights cut out of an ancestor `depth` zooms up, at `size` pixels a side. The ground keeps the shape it
/// had; the finer grid adds room for what is carved into it.
Heights upsample(const Heights& ancestor, uint8_t depth, uint32_t x, uint32_t y, int32_t size);

/// Heights packed as DEM pixels in an encoding
PremultipliedImage encodeHeights(const Heights&, Tileset::RasterEncoding);

/// The ancestor of a fine tile at the source's most detailed zoom
CanonicalTileID fineTileAncestor(const CanonicalTileID&, uint8_t sourceMaxZoom);

} // namespace terrain
} // namespace mln
