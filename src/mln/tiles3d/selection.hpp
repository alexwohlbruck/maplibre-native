#pragma once

#include <mln/tiles3d/tileset.hpp>

#include <vector>

namespace mln {
namespace tiles3d {

struct View {
    /// The camera in ECEF.
    Vec3 eye{};
    /// Clip from Mercator x and y (0–1) and height in Mercator units; column-major.
    Mat4 clip{};
    /// Viewport height over 2 tan(fovy / 2), in the units the error is measured in (logical pixels).
    double sseFactor = 1;
    /// Screen-space error a tile may show before it refines (the web's `errorTarget`).
    double maxError = 16;
    /// Metres the mesh is raised by to meet the map's ground.
    double groundOffset = 0;
    /// Whether `groundOffset` has been measured. Until it is, each box is culled as if its lowest point stood on the
    /// map's ground, `groundHeight` metres up, as the mesh will once it is measured.
    bool groundMeasured = true;
    double groundHeight = 0;
    uint64_t frame = 0;
};

struct Selection {
    struct Request {
        Tile* tile;
        int depth;
        double distance;
    };
    std::vector<Tile*> draw;
    std::vector<Request> requests;
};

/// Chooses the tiles to draw from `root` for `view` by screen-space error. A tile that refines is drawn in place of its
/// children until every visible child can draw (REPLACE); `ADD` tiles draw with theirs. Every tile wanted and not yet
/// loaded is asked for, nearest the root first.
Selection select(Tile& root, const View&);

/// Whether any part of `box` may be on screen.
bool visible(const Box&, const View&);

} // namespace tiles3d
} // namespace mln
