#pragma once

#include <mln/objects/object_specs.hpp>
#include <mln/renderer/bucket.hpp>

#include <memory>
#include <vector>

namespace mln {

/// The objects one tile places, read on the tile worker: every spec of the layer's source run over the tile's
/// features. The object layer stands them on the ground and draws them.
class ObjectBucket final : public Bucket {
public:
    /// The tile's objects, or null when it places none
    static std::shared_ptr<ObjectBucket> create(objects::ObjectSource, const GeometryTileData&, const CanonicalTileID&);

    void upload(gfx::UploadPass&) override { uploaded = true; }
    bool hasData() const override { return !placements.empty(); }

    std::vector<objects::Placement> placements;

private:
    ObjectBucket() = default;
};

} // namespace mln
