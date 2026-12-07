#include <mln/renderer/buckets/tunnel_bucket.hpp>

#include <mln/tunnels/cut_tile.hpp>

namespace mln {

std::shared_ptr<TunnelBucket> TunnelBucket::create(const GeometryTileLayer& layer) {
    std::shared_ptr<TunnelBucket> bucket(new TunnelBucket());
    bucket->cuts = tunnels::readCuts(layer);
    bucket->beds = terrain::readBeds(layer);
    return bucket->hasData() ? bucket : nullptr;
}

} // namespace mln
