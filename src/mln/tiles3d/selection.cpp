#include <mln/tiles3d/selection.hpp>

#include <algorithm>
#include <cmath>

namespace mln {
namespace tiles3d {

namespace {

/// Boxes larger than this are never culled: their corners say nothing useful about a curved surface.
constexpr double cullableHalfAxis = 100'000;

class Selector {
public:
    Selector(const View& view_, Selection& out_)
        : view(view_),
          out(out_) {}

    bool visit(Tile& tile) {
        if (!visible(tile.volume, view)) return true;
        tile.lastUsed = view.frame;
        const double distance = tile.volume.distanceTo(view.eye);

        if (tile.content == Tile::Content::Tileset) {
            if (tile.state != Tile::State::Ready) {
                if (tile.state != Tile::State::Failed) ask(tile, distance);
                return tile.state == Tile::State::Failed;
            }
            return visitChildren(tile);
        }

        const double sse = tile.geometricError * view.sseFactor / std::max(distance, 1e-3);
        const bool refine = sse > view.maxError && !tile.children.empty();
        if (!refine) return drawOwn(tile, distance);

        const std::size_t mark = out.draw.size();
        if (!tile.replace) {
            const bool own = drawOwn(tile, distance);
            return visitChildren(tile) && own;
        }
        if (visitChildren(tile)) return true;
        if (tile.content != Tile::Content::Mesh) return false;
        ask(tile, distance);
        if (tile.state != Tile::State::Ready) return false;
        out.draw.resize(mark);
        out.draw.push_back(&tile);
        return true;
    }

private:
    bool visitChildren(Tile& tile) {
        bool complete = true;
        for (const auto& child : tile.children) complete = visit(*child) && complete;
        return complete;
    }

    bool drawOwn(Tile& tile, double distance) {
        if (tile.content != Tile::Content::Mesh || tile.state == Tile::State::Failed) return true;
        ask(tile, distance);
        if (tile.state != Tile::State::Ready) return false;
        out.draw.push_back(&tile);
        return true;
    }

    void ask(Tile& tile, double distance) {
        if (tile.state == Tile::State::Unloaded) out.requests.push_back({&tile, tile.depth, distance});
    }

    const View& view;
    Selection& out;
};

} // namespace

bool visible(const Box& box, const View& view) {
    if (box.largestHalfAxis() > cullableHalfAxis) return true;
    std::array<Geodetic, 8> corners{};
    std::ranges::transform(box.corners(), corners.begin(), toGeodetic);
    const double offset = view.groundMeasured
                              ? view.groundOffset
                              : view.groundHeight - std::ranges::min(corners, {}, &Geodetic::height).height;
    std::array<int, 5> outside{};
    for (const auto& g : corners) {
        const auto [x, y] = mercator(g.lng, g.lat);
        const double z = (g.height + offset) * perMetreAt(g.lat);
        const auto& m = view.clip;
        const double cx = m[0] * x + m[4] * y + m[8] * z + m[12];
        const double cy = m[1] * x + m[5] * y + m[9] * z + m[13];
        const double cw = m[3] * x + m[7] * y + m[11] * z + m[15];
        outside[0] += cx < -cw;
        outside[1] += cx > cw;
        outside[2] += cy < -cw;
        outside[3] += cy > cw;
        outside[4] += cw <= 0;
    }
    return std::ranges::none_of(outside, [](int n) { return n == 8; });
}

Selection select(Tile& root, const View& view) {
    Selection out;
    Selector(view, out).visit(root);
    std::ranges::sort(out.requests, [](const auto& a, const auto& b) {
        return a.depth != b.depth ? a.depth < b.depth : a.distance < b.distance;
    });
    return out;
}

} // namespace tiles3d
} // namespace mln
