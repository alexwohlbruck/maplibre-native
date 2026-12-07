#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace mln {

class GeometryTileLayer;

/// The bounding boxes of a tile layer's features in a coarse grid, so a read of the features over an area decodes
/// the layer's geometry once rather than on every read (Renderer::querySourceFeatures with bounds).
class FeatureAreaIndex {
public:
    explicit FeatureAreaIndex(const GeometryTileLayer&);

    /// The features whose bounding box meets `area` (min x, min y, max x, max y, in tile units), in layer order.
    std::vector<std::size_t> query(const std::array<double, 4>& area) const;

    static constexpr int cells = 16;

private:
    struct Box {
        float minX, minY, maxX, maxY;
    };
    std::array<int, 2> cellRange(double min, double max) const;

    std::vector<Box> boxes;
    std::array<std::vector<uint32_t>, cells * cells> grid;
};

} // namespace mln
