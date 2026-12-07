#pragma once

#include <mln/landmarks/landmarks.hpp>
#include <mln/renderer/bucket.hpp>
#include <mln/style/layers/landmark_layer_impl.hpp>
#include <mln/tile/geometry_tile_data.hpp>

#include <memory>
#include <vector>

namespace mln {

/// What one tile holds for the landmarks, read on the tile worker: its placements, or for a building source, its own
/// copy of the tile's data, which the drawing layer searches for buildings lying under a model.
class LandmarkBucket final : public Bucket {
public:
    /// The tile's placements or buildings, or null when it has none
    static std::shared_ptr<LandmarkBucket> create(landmarks::LandmarkRole,
                                                  const std::string& sourceLayer,
                                                  const GeometryTileData&,
                                                  const CanonicalTileID&);

    void upload(gfx::UploadPass&) override { uploaded = true; }
    bool hasData() const override { return !placements.empty() || data; }

    std::vector<landmarks::Landmark> placements;
    std::shared_ptr<const GeometryTileData> data;

private:
    LandmarkBucket() = default;
};

} // namespace mln
