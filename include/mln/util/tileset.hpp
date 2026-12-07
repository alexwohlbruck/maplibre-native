#pragma once

#include <mln/util/range.hpp>
#include <mln/util/constants.hpp>
#include <mln/util/geo.hpp>

#include <vector>
#include <string>
#include <cstdint>
#include <map>
#include <optional>

namespace mln {

class Tileset {
public:
    enum class Scheme : bool {
        XYZ,
        TMS
    };
    enum class RasterEncoding : std::uint8_t {
        Mapbox,    // Mapbox DEM
        Terrarium, // Terrarium DEM
    };
    enum class VectorEncoding : std::uint8_t {
        Mapbox, // Mapbox Vector Tiles (MVT)
        MLT,    // MapLibre Tiles
    };

    std::vector<std::string> tiles;
    Range<uint8_t> zoomRange;
    std::string attribution;
    Scheme scheme;
    std::optional<RasterEncoding> rasterEncoding;
    std::optional<VectorEncoding> vectorEncoding;
    std::optional<LatLngBounds> bounds;
    // Not in the TileJSON spec, but servers publish it and maplibre-gl-js honours it.
    std::optional<uint16_t> tileSize;
    /// raster-dem only: tiles past the most detailed zoom, up to this one, are upsampled from it where terrain
    /// carvings ask for them, and empty elsewhere (the style's `parchment:fine-maxzoom`)
    std::optional<uint8_t> fineMaxZoom;
    /// vector only: the property a feature's id is read from, by source-layer; under "" for every layer (the style's
    /// `promoteId`)
    std::map<std::string, std::string> promoteId;

    Tileset(std::vector<std::string> tiles_ = std::vector<std::string>(),
            Range<uint8_t> zoomRange_ = {0, util::DEFAULT_MAX_ZOOM},
            std::string attribution_ = {},
            Scheme scheme_ = Scheme::XYZ,
            std::optional<RasterEncoding> rasterEncoding_ = std::nullopt,
            std::optional<VectorEncoding> encoding_ = std::nullopt)
        : tiles(std::move(tiles_)),
          zoomRange(zoomRange_),
          attribution(std::move(attribution_)),
          scheme(scheme_),
          rasterEncoding(rasterEncoding_),
          vectorEncoding(encoding_) {}

    // TileJSON also includes center and zoom but they are not used by mbgl.

    bool operator==(const Tileset&) const = default;
    bool operator!=(const Tileset&) const = default;
};

} // namespace mln
