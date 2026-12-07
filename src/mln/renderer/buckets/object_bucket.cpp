#include <mln/renderer/buckets/object_bucket.hpp>

namespace mln {

std::shared_ptr<ObjectBucket> ObjectBucket::create(objects::ObjectSource source,
                                                   const GeometryTileData& data,
                                                   const CanonicalTileID& tile) {
    std::shared_ptr<ObjectBucket> bucket(new ObjectBucket());
    bucket->placements = objects::placeTile(source, data, tile);
    return bucket->hasData() ? bucket : nullptr;
}

} // namespace mln
