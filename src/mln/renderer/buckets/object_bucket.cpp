#include <mln/renderer/buckets/object_bucket.hpp>

namespace mln {

std::shared_ptr<ObjectBucket> ObjectBucket::create(objects::ObjectSource source,
                                                   const GeometryTileData& data,
                                                   const CanonicalTileID& tile) {
    std::shared_ptr<ObjectBucket> bucket(new ObjectBucket());
    bucket->placements = objects::placeTile(source, data, tile);
    // Furniture specs run entirely per tile; gatherSpecs only reads Detail and Basemap tiles.
    if (source != objects::ObjectSource::Furniture) {
        bucket->data = data.clone();
    }
    return bucket;
}

} // namespace mln
