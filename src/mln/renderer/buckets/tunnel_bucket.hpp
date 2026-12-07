#pragma once

#include <mln/renderer/bucket.hpp>
#include <mln/terrain/road_beds.hpp>
#include <mln/tunnels/portal_mesh.hpp>

#include <memory>
#include <vector>

namespace mln {

class GeometryTileLayer;

/// A cut tile's tunnel cuts and road beds, read on the tile worker. The tunnel layer builds its portals from every
/// tile's.
class TunnelBucket final : public Bucket {
public:
    /// The cuts and beds in the tile's `tunnel_cuts` layer, or null when none holds together
    static std::shared_ptr<TunnelBucket> create(const GeometryTileLayer&);

    void upload(gfx::UploadPass&) override { uploaded = true; }
    bool hasData() const override { return !cuts.empty() || !beds.empty(); }

    std::vector<tunnels::ServedCut> cuts;
    std::vector<terrain::ServedBed> beds;

private:
    TunnelBucket() = default;
};

} // namespace mln
