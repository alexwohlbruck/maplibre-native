#pragma once

#include <mln/renderer/bucket.hpp>
#include <mln/tunnels/portal_mesh.hpp>

#include <memory>
#include <vector>

namespace mln {

class GeometryTileLayer;

/// A cut tile's tunnel cuts, read on the tile worker. The tunnel layer builds its portals from every tile's.
class TunnelBucket final : public Bucket {
public:
    /// The cuts in the tile's `tunnel_cuts` layer, or null when none holds together
    static std::shared_ptr<TunnelBucket> create(const GeometryTileLayer&);

    void upload(gfx::UploadPass&) override { uploaded = true; }
    bool hasData() const override { return !cuts.empty(); }

    std::vector<tunnels::ServedCut> cuts;

private:
    TunnelBucket() = default;
};

} // namespace mln
