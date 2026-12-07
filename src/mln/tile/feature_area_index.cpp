#include <mln/tile/feature_area_index.hpp>

#include <mln/tile/geometry_tile_data.hpp>
#include <mln/util/constants.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace mln {

FeatureAreaIndex::FeatureAreaIndex(const GeometryTileLayer& layer) {
    const auto count = layer.featureCount();
    boxes.reserve(count);
    for (std::size_t i = 0; i < count; i++) {
        Box box{std::numeric_limits<float>::infinity(),
                std::numeric_limits<float>::infinity(),
                -std::numeric_limits<float>::infinity(),
                -std::numeric_limits<float>::infinity()};
        const auto feature = layer.getFeature(i);
        for (const auto& ring : feature->getGeometries()) {
            for (const auto& point : ring) {
                box.minX = std::min<float>(box.minX, point.x);
                box.minY = std::min<float>(box.minY, point.y);
                box.maxX = std::max<float>(box.maxX, point.x);
                box.maxY = std::max<float>(box.maxY, point.y);
            }
        }
        boxes.push_back(box);
        if (box.minX > box.maxX) continue;
        const auto [x0, x1] = cellRange(box.minX, box.maxX);
        const auto [y0, y1] = cellRange(box.minY, box.maxY);
        for (int y = y0; y <= y1; y++) {
            for (int x = x0; x <= x1; x++) grid[y * cells + x].push_back(static_cast<uint32_t>(i));
        }
    }
}

std::array<int, 2> FeatureAreaIndex::cellRange(double min, double max) const {
    // Features reaching into the tile's buffer fall in the edge cells
    const auto cell = [](double v) {
        return std::clamp(static_cast<int>(std::floor(v * cells / util::EXTENT)), 0, cells - 1);
    };
    return {cell(min), cell(max)};
}

std::vector<std::size_t> FeatureAreaIndex::query(const std::array<double, 4>& area) const {
    const auto& [minX, minY, maxX, maxY] = area;
    std::vector<std::size_t> out;
    if (minX > maxX || minY > maxY) return out;
    std::vector<bool> seen(boxes.size());
    const auto [x0, x1] = cellRange(minX, maxX);
    const auto [y0, y1] = cellRange(minY, maxY);
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            for (const auto i : grid[y * cells + x]) {
                if (seen[i]) continue;
                seen[i] = true;
                const auto& box = boxes[i];
                if (box.minX <= maxX && box.maxX >= minX && box.minY <= maxY && box.maxY >= minY) out.push_back(i);
            }
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

} // namespace mln
