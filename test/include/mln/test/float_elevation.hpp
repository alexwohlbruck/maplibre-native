#pragma once

#include <mln/terrain/carving.hpp>

#include <functional>
#include <vector>

namespace mln {
namespace test {

/// A DEM tile's heights in a plain float array, as the web's carving tests keep them
class FloatElevation final : public terrain::Elevation {
public:
    FloatElevation(int32_t dim_, int32_t border_, const std::function<double(int32_t x, int32_t y)>& height)
        : size(dim_),
          edge(border_),
          stride(dim_ + 2 * border_),
          data(static_cast<size_t>(stride) * stride) {
        for (int32_t y = -edge; y < size + edge; y++) {
            for (int32_t x = -edge; x < size + edge; x++) data[index(x, y)] = static_cast<float>(height(x, y));
        }
    }

    int32_t dim() const override { return size; }
    int32_t border() const override { return edge; }
    double get(int32_t x, int32_t y) const override { return data[index(x, y)]; }
    void set(int32_t x, int32_t y, double metres) override { data[index(x, y)] = static_cast<float>(metres); }

    size_t index(int32_t x, int32_t y) const { return static_cast<size_t>(y + edge) * stride + x + edge; }

    const int32_t size;
    const int32_t edge;
    const int32_t stride;
    std::vector<float> data;
};

} // namespace test
} // namespace mln
