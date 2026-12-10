#pragma once

#include <mln/actor/actor_ref.hpp>
#include <mln/terrain/terrain_carver.hpp>
#include <mln/tile/tile_id.hpp>
#include <mln/util/image.hpp>
#include <mln/util/tileset.hpp>

#include <memory>
#include <optional>
#include <string>

namespace mln {

class RasterDEMTile;

class RasterDEMTileWorker {
public:
    RasterDEMTileWorker(const ActorRef<RasterDEMTileWorker>&, ActorRef<RasterDEMTile>);

    /// `data` is the tile's own, or for a fine tile (one past the source's most detailed zoom) its ancestor's at
    /// `fineFrom`, which it is upsampled from inside the carvings' focus areas and left empty elsewhere. The
    /// carvings are carved into the decoded heights.
    void parse(const std::shared_ptr<const std::string>& data,
               uint64_t correlationID,
               Tileset::RasterEncoding encoding,
               CanonicalTileID id,
               std::optional<CanonicalTileID> fineFrom,
               terrain::CarvingSetPtr carvings);

private:
    ActorRef<RasterDEMTile> parent;
    std::shared_ptr<const std::string> cachedData;
    Tileset::RasterEncoding cachedEncoding = Tileset::RasterEncoding::Mapbox;
    CanonicalTileID cachedID{0, 0, 0};
    std::optional<CanonicalTileID> cachedFineFrom;
    std::optional<PremultipliedImage> cachedBaseImage;
};

} // namespace mln
