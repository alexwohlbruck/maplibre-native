#include <mln/decks/mesh_segments.hpp>

#include <algorithm>
#include <limits>

namespace mln {
namespace decks {

MeshSegments segmentMesh(const DeckMesh& mesh) {
    constexpr std::size_t maxVertices = std::numeric_limits<uint16_t>::max() + 1;
    const auto end = static_cast<uint32_t>(mesh.indices.size());
    const std::array<uint32_t, meshRangeCount + 1> bounds = {0,
                                                             std::min(mesh.ranges.paintFrom, end),
                                                             std::min(mesh.ranges.railsFrom, end),
                                                             std::min(mesh.ranges.routesFrom, end),
                                                             end};

    MeshSegments out;
    out.vertices.reserve(mesh.vertices.size());
    out.indices.reserve(mesh.indices.size());
    std::vector<int32_t> local(mesh.vertices.size(), -1);
    std::vector<uint32_t> used;

    for (std::size_t range = 0; range < meshRangeCount; range++) {
        auto& segments = out.ranges[range];
        const auto open = [&] {
            for (const auto v : used) local[v] = -1;
            used.clear();
            segments.push_back({out.vertices.size(), 0, out.indices.size(), 0});
        };
        for (uint32_t i = bounds[range]; i + 3 <= bounds[range + 1]; i += 3) {
            const std::array<uint32_t, 3> triangle = {mesh.indices[i], mesh.indices[i + 1], mesh.indices[i + 2]};
            const auto fresh = std::ranges::count_if(triangle, [&](uint32_t v) { return local[v] < 0; });
            if (segments.empty() || segments.back().vertexLength + fresh > maxVertices) open();
            auto& segment = segments.back();
            for (const auto v : triangle) {
                if (local[v] < 0) {
                    local[v] = static_cast<int32_t>(segment.vertexLength++);
                    used.push_back(v);
                    out.vertices.push_back(mesh.vertices[v]);
                }
                out.indices.push_back(static_cast<uint16_t>(local[v]));
                segment.indexLength++;
            }
        }
        for (const auto v : used) local[v] = -1;
        used.clear();
    }
    return out;
}

Bounds extentOf(const DeckMesh& mesh) {
    Bounds b{.minX = std::numeric_limits<double>::infinity(),
             .minY = std::numeric_limits<double>::infinity(),
             .maxX = -std::numeric_limits<double>::infinity(),
             .maxY = -std::numeric_limits<double>::infinity()};
    for (const auto& vertex : mesh.vertices) {
        b.minX = std::min<double>(b.minX, vertex.position[0]);
        b.maxX = std::max<double>(b.maxX, vertex.position[0]);
        b.minY = std::min<double>(b.minY, vertex.position[1]);
        b.maxY = std::max<double>(b.maxY, vertex.position[1]);
    }
    return {.minX = mesh.origin[0] + b.minX,
            .minY = mesh.origin[1] + b.minY,
            .maxX = mesh.origin[0] + b.maxX,
            .maxY = mesh.origin[1] + b.maxY};
}

} // namespace decks
} // namespace mln
