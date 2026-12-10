#include <mln/tile/raster_dem_tile_worker.hpp>
#include <mln/tile/raster_dem_tile.hpp>
#include <mln/renderer/buckets/hillshade_bucket.hpp>
#include <mln/actor/actor.hpp>
#include <mln/terrain/fine_terrain.hpp>
#include <mln/util/premultiply.hpp>

namespace mln {

RasterDEMTileWorker::RasterDEMTileWorker(const ActorRef<RasterDEMTileWorker>&, ActorRef<RasterDEMTile> parent_)
    : parent(std::move(parent_)) {}

void RasterDEMTileWorker::parse(const std::shared_ptr<const std::string>& data,
                                uint64_t correlationID,
                                Tileset::RasterEncoding encoding,
                                CanonicalTileID id,
                                std::optional<CanonicalTileID> fineFrom,
                                terrain::CarvingSetPtr carvings) {
    // No data, or a fine tile no carving asked for: an empty tile, which leaves the ground to its parent
    if (!data || (fineFrom && !(carvings && carvings->focuses(id)))) {
        parent.invoke(&RasterDEMTile::onParsed, nullptr, correlationID);
        return;
    }

    try {
        // Reuse the decoded (and upsampled) base DEM image when reparsing for a carving update.
        const bool cacheHit = cachedBaseImage && cachedData == data && cachedEncoding == encoding && cachedID == id &&
                              cachedFineFrom == fineFrom;
        if (!cacheHit) {
            auto image = decodeImage(*data);
            if (fineFrom) {
                const auto depth = static_cast<uint8_t>(id.z - fineFrom->z);
                const auto size = static_cast<int32_t>(image.size.width);
                image = terrain::encodeHeights(terrain::upsample(terrain::decodeHeights(image, encoding),
                                                                 depth,
                                                                 id.x - (fineFrom->x << depth),
                                                                 id.y - (fineFrom->y << depth),
                                                                 size),
                                               encoding);
            }
            cachedData = data;
            cachedEncoding = encoding;
            cachedID = id;
            cachedFineFrom = fineFrom;
            cachedBaseImage = std::move(image);
        }
        auto bucket = std::make_unique<HillshadeBucket>(DEMData(*cachedBaseImage, encoding));
        if (carvings && !carvings->empty()) {
            carvings->carve(bucket->getDEMData(), id);
        }
        (void)bucket->getElevationGrid();
        parent.invoke(&RasterDEMTile::onParsed, std::move(bucket), correlationID);
    } catch (...) {
        parent.invoke(&RasterDEMTile::onError, std::current_exception(), correlationID);
    }
}

} // namespace mln
