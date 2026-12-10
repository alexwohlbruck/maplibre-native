#include <mln/renderer/terrain_elevation_index.hpp>

#include <mln/geometry/dem_data.hpp>
#include <mln/math/clamp.hpp>
#include <mln/map/transform_state.hpp>
#include <mln/util/projection.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>

namespace mln {

TerrainElevationIndex::Grid::Grid(const DEMData& dem)
    : dim(dem.dim) {
    const int32_t side = dim + 2;
    heights.resize(static_cast<size_t>(side) * side);
    const auto* img = dem.getImage();
    if (!img || !img->data || dim <= 0) {
        return;
    }
    const auto& unpack = dem.getUnpackVector();
    const float r = unpack[0];
    const float g = unpack[1];
    const float b = unpack[2];
    const float off = unpack[3];
    const bool terrarium = dem.encoding == Tileset::RasterEncoding::Terrarium;
    const uint8_t* const base = img->data.get();
    const size_t strideBytes = static_cast<size_t>(dem.stride) * 4;
    float maxH = maxHeight;
    float* dst = heights.data();
    for (int32_t y = -1; y <= dim; ++y) {
        const uint8_t* src = base + static_cast<size_t>(y + 2) * strideBytes + 4; // x = -1 -> col 1
        for (int32_t x = 0; x < side; ++x, src += 4) {
            float h = static_cast<float>(src[0]) * r + static_cast<float>(src[1]) * g +
                      static_cast<float>(src[2]) * b - off;
            if (terrarium && h == -32768.0f) {
                h = 0.0f;
            }
            dst[x] = h;
            if (h > maxH) {
                maxH = h;
            }
        }
        dst += side;
    }
    maxHeight = maxH;
}

std::shared_ptr<const TerrainElevationIndex::Grid> TerrainElevationIndex::Grid::withUpdatedBorders(
    const DEMData& dem) const {
    const auto* img = dem.getImage();
    if (!img || !img->data || dem.dim != dim || dim <= 0) {
        return std::make_shared<const Grid>(dem);
    }
    auto copy = std::make_shared<Grid>(*this);
    const int32_t side = dim + 2;
    const auto& unpack = dem.getUnpackVector();
    const float r = unpack[0];
    const float g = unpack[1];
    const float b = unpack[2];
    const float off = unpack[3];
    const bool terrarium = dem.encoding == Tileset::RasterEncoding::Terrarium;
    const uint8_t* const base = img->data.get();
    const size_t strideBytes = static_cast<size_t>(dem.stride) * 4;
    const auto decode = [&](const uint8_t* px) {
        float h = static_cast<float>(px[0]) * r + static_cast<float>(px[1]) * g + static_cast<float>(px[2]) * b - off;
        return (terrarium && h == -32768.0f) ? 0.0f : h;
    };
    float maxH = copy->maxHeight;
    float* const dst = copy->heights.data();
    // Top (y = -1) and bottom (y = dim) rows
    for (const int32_t y : {-1, dim}) {
        const uint8_t* src = base + static_cast<size_t>(y + 2) * strideBytes + 4;
        float* row = dst + static_cast<size_t>(y + 1) * side;
        for (int32_t x = 0; x < side; ++x, src += 4) {
            const float h = decode(src);
            row[x] = h;
            if (h > maxH) maxH = h;
        }
    }
    // Left (x = -1 -> col 0) and right (x = dim -> col side - 1) columns for interior rows
    for (int32_t y = 0; y < dim; ++y) {
        const uint8_t* rowSrc = base + static_cast<size_t>(y + 2) * strideBytes + 4;
        float* row = dst + static_cast<size_t>(y + 1) * side;
        const float left = decode(rowSrc);
        const float right = decode(rowSrc + static_cast<size_t>(side - 1) * 4);
        row[0] = left;
        row[side - 1] = right;
        if (left > maxH) maxH = left;
        if (right > maxH) maxH = right;
    }
    copy->maxHeight = maxH;
    return copy;
}

TerrainElevationIndex::TerrainElevationIndex(std::vector<Tile> tiles_,
                                             float exaggeration_,
                                             std::vector<UnwrappedTileID> meshTiles_)
    : tiles(std::move(tiles_)),
      meshTiles(std::move(meshTiles_)),
      exaggeration(exaggeration_) {
    for (const auto& tile : tiles) {
        const uint8_t z = tile.id.canonical.z;
        auto level = std::find_if(levels.begin(), levels.end(), [z](const Level& l) { return l.z == z; });
        if (level == levels.end()) {
            levels.push_back(Level{.z = z, .tiles = {}});
            level = std::prev(levels.end());
        }
        const int64_t across = int64_t{1} << z;
        const int64_t x = static_cast<int64_t>(tile.id.wrap) * across + tile.id.canonical.x;
        level->tiles.emplace(key(x, tile.id.canonical.y), &tile);
        maxElevation = std::max(maxElevation, static_cast<double>(tile.grid->maxHeight) * exaggeration);
    }
    std::sort(levels.begin(), levels.end(), [](const Level& a, const Level& b) { return a.z > b.z; });
    for (const auto& id : meshTiles) {
        const uint8_t z = id.canonical.z;
        auto level = std::find_if(meshLevels.begin(), meshLevels.end(), [z](const MeshLevel& l) { return l.z == z; });
        if (level == meshLevels.end()) {
            meshLevels.push_back(MeshLevel{.z = z, .tiles = {}});
            level = std::prev(meshLevels.end());
        }
        const int64_t across = int64_t{1} << z;
        level->tiles.insert(key(static_cast<int64_t>(id.wrap) * across + id.canonical.x, id.canonical.y));
    }
    std::sort(meshLevels.begin(), meshLevels.end(), [](const MeshLevel& a, const MeshLevel& b) { return a.z > b.z; });
}

namespace {

// Bilinear interpolation of the DEM texels at (u, v) in the tile (0 to 1 across it), as
// RenderTerrain::getElevation and the shaders' get_elevation: pixel i holds the height of its cell,
// centred at (i + 0.5) / dim, so a point maps to pixel coordinate uv * dim - 0.5, which reaches into
// the border within half a pixel of the tile's edge. Unexaggerated metres.
double sampleGrid(const TerrainElevationIndex::Grid& grid, double u, double v) {
    const auto dim = static_cast<double>(grid.dim);
    const double px = util::clamp(u * dim - 0.5, -0.5, dim - 0.5);
    const double py = util::clamp(v * dim - 0.5, -0.5, dim - 0.5);
    const auto x0 = static_cast<int32_t>(std::floor(px));
    const auto y0 = static_cast<int32_t>(std::floor(py));
    const double tx = px - x0;
    const double ty = py - y0;
    const double tl = grid.get(x0, y0);
    const double tr = grid.get(x0 + 1, y0);
    const double bl = grid.get(x0, y0 + 1);
    const double br = grid.get(x0 + 1, y0 + 1);
    const double top = tl + (tr - tl) * tx;
    const double bottom = bl + (br - bl) * tx;
    return top + (bottom - top) * ty;
}

} // namespace

const TerrainElevationIndex::Tile* TerrainElevationIndex::findTile(const Point<double>& world0,
                                                                   uint8_t maxZoom,
                                                                   Point<double>& inTile) const {
    for (const auto& level : levels) {
        if (level.z > maxZoom) {
            continue;
        }
        const Point<double> world = world0 * static_cast<double>(1u << level.z);
        const double fx = std::floor(world.x);
        const double fy = std::floor(world.y);
        const auto found = level.tiles.find(key(static_cast<int64_t>(fx), static_cast<int64_t>(fy)));
        if (found != level.tiles.end()) {
            inTile = {world.x - fx, world.y - fy};
            return found->second;
        }
    }
    return nullptr;
}

double TerrainElevationIndex::sampleMeshCell(const Tile& dem,
                                             uint8_t meshZ,
                                             double meshLocalX,
                                             double meshLocalY,
                                             const Point<double>& inDEM) {
    constexpr double cells = meshCells;
    const double gx = meshLocalX * cells;
    const double gy = meshLocalY * cells;
    const double fx = gx - std::min(std::floor(gx), cells - 1);
    const double fy = gy - std::min(std::floor(gy), cells - 1);
    const double cellInDEM = std::exp2(static_cast<double>(dem.id.canonical.z) - meshZ) / cells;
    const auto corner = [&](double x, double y) {
        return sampleGrid(*dem.grid, inDEM.x + (x - fx) * cellInDEM, inDEM.y + (y - fy) * cellInDEM);
    };
    const double tr = corner(1, 0);
    const double bl = corner(0, 1);
    if (fx + fy <= 1.0) {
        const double tl = corner(0, 0);
        return tl + (tr - tl) * fx + (bl - tl) * fy;
    }
    const double br = corner(1, 1);
    return br + (bl - br) * (1.0 - fx) + (tr - br) * (1.0 - fy);
}

std::optional<double> TerrainElevationIndex::getMeshElevation(const Point<double>& world0) const {
    for (const auto& level : meshLevels) {
        const Point<double> world = world0 * static_cast<double>(1u << level.z);
        const double tileX = std::floor(world.x);
        const double tileY = std::floor(world.y);
        if (!level.tiles.contains(key(static_cast<int64_t>(tileX), static_cast<int64_t>(tileY)))) {
            continue;
        }
        Point<double> inDEM;
        const Tile* dem = findTile(world0, level.z, inDEM);
        if (!dem) {
            return std::nullopt;
        }
        return sampleMeshCell(*dem, level.z, world.x - tileX, world.y - tileY, inDEM);
    }
    return std::nullopt;
}

std::optional<double> TerrainElevationIndex::getElevationForWorld(const Point<double>& world) const {
    if (const auto drawn = getMeshElevation(world)) {
        return *drawn * exaggeration;
    }
    Point<double> inTile;
    const Tile* tile = findTile(world, std::numeric_limits<uint8_t>::max(), inTile);
    if (!tile) {
        return std::nullopt;
    }
    return sampleGrid(*tile->grid, inTile.x, inTile.y) * exaggeration;
}

std::optional<double> TerrainElevationIndex::getElevation(const LatLng& latLng) const {
    return getElevationForWorld(Projection::project(latLng, 0));
}

std::optional<double> TerrainElevationIndex::WorldSampler::sample(double worldX, double worldY) {
    const Point<double> world0{worldX, worldY};
    if (cachedMeshLevel == 0 && cachedMeshDem) {
        const auto& ml = index.meshLevels[static_cast<size_t>(cachedMeshLevel)];
        const double scale = static_cast<double>(1u << ml.z);
        const double wx = worldX * scale;
        const double wy = worldY * scale;
        const int64_t tx = static_cast<int64_t>(std::floor(wx));
        const int64_t ty = static_cast<int64_t>(std::floor(wy));
        if (tx == cachedMeshX && ty == cachedMeshY) {
            const double dScale = static_cast<double>(1u << cachedMeshDem->id.canonical.z);
            const double dx = worldX * dScale;
            const double dy = worldY * dScale;
            const int64_t dtx = static_cast<int64_t>(std::floor(dx));
            const int64_t dty = static_cast<int64_t>(std::floor(dy));
            const int64_t demX = static_cast<int64_t>(cachedMeshDem->id.wrap) * (int64_t{1} << cachedMeshDem->id.canonical.z) +
                                 cachedMeshDem->id.canonical.x;
            if (dtx == demX && dty == cachedMeshDem->id.canonical.y) {
                return sampleMeshCell(
                           *cachedMeshDem, ml.z, wx - static_cast<double>(tx), wy - static_cast<double>(ty),
                           {dx - static_cast<double>(dtx), dy - static_cast<double>(dty)}) *
                       index.exaggeration;
            }
        }
    }

    for (size_t i = 0; i < index.meshLevels.size(); ++i) {
        const auto& level = index.meshLevels[i];
        const double scale = static_cast<double>(1u << level.z);
        const double wx = worldX * scale;
        const double wy = worldY * scale;
        const double tileX = std::floor(wx);
        const double tileY = std::floor(wy);
        const int64_t tx = static_cast<int64_t>(tileX);
        const int64_t ty = static_cast<int64_t>(tileY);
        if (!level.tiles.contains(key(tx, ty))) {
            continue;
        }
        Point<double> inDEM;
        const Tile* dem = index.findTile(world0, level.z, inDEM);
        if (!dem) {
            return std::nullopt;
        }
        cachedMeshLevel = static_cast<int>(i);
        cachedMeshX = tx;
        cachedMeshY = ty;
        cachedMeshDem = dem;
        return sampleMeshCell(*dem, level.z, wx - tileX, wy - tileY, inDEM) * index.exaggeration;
    }

    if (cachedDem) {
        const double scale = static_cast<double>(1u << cachedDemZ);
        const double wx = worldX * scale;
        const double wy = worldY * scale;
        const int64_t tx = static_cast<int64_t>(std::floor(wx));
        const int64_t ty = static_cast<int64_t>(std::floor(wy));
        if (tx == cachedDemX && ty == cachedDemY) {
            return sampleGrid(*cachedDem->grid, wx - static_cast<double>(tx), wy - static_cast<double>(ty)) *
                   index.exaggeration;
        }
    }
    Point<double> inTile;
    const Tile* tile = index.findTile(world0, std::numeric_limits<uint8_t>::max(), inTile);
    if (!tile) {
        return std::nullopt;
    }
    cachedDem = tile;
    cachedDemZ = tile->id.canonical.z;
    cachedDemX = static_cast<int64_t>(tile->id.wrap) * (int64_t{1} << cachedDemZ) + tile->id.canonical.x;
    cachedDemY = tile->id.canonical.y;
    return sampleGrid(*tile->grid, inTile.x, inTile.y) * index.exaggeration;
}

uint64_t TerrainElevationIndex::elevationKeyAt(const LatLng& latLng) const {
    const Point<double> world = Projection::project(latLng, 0);
    uint64_t h = 0x9e3779b97f4a7c15ULL;
    const auto mix = [&h](uint64_t v) {
        h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
    };
    mix(std::bit_cast<uint32_t>(exaggeration));
    for (const auto& level : meshLevels) {
        const Point<double> w = world * static_cast<double>(1u << level.z);
        const uint64_t mk = key(static_cast<int64_t>(std::floor(w.x)), static_cast<int64_t>(std::floor(w.y)));
        if (!level.tiles.contains(mk)) continue;
        Point<double> inDEM;
        const Tile* dem = findTile(world, level.z, inDEM);
        if (!dem) return 0;
        mix(1);
        mix(level.z);
        mix(mk);
        mix(reinterpret_cast<uintptr_t>(dem->grid.get()));
        return h ? h : 1;
    }
    Point<double> inTile;
    const Tile* tile = findTile(world, std::numeric_limits<uint8_t>::max(), inTile);
    if (!tile) return 0;
    mix(2);
    mix(tile->id.canonical.z);
    mix(reinterpret_cast<uintptr_t>(tile->grid.get()));
    return h ? h : 1;
}

uint64_t TerrainElevationIndex::elevationKeyForBox(const Point<double>& minWorld,
                                                   const Point<double>& maxWorld) const {
    if (levels.empty()) return 0;
    uint64_t h = 0x9e3779b97f4a7c15ULL;
    const auto mix = [&h](uint64_t v) {
        h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
    };
    mix(std::bit_cast<uint32_t>(exaggeration));
    for (const auto& level : meshLevels) {
        const double scale = static_cast<double>(1u << level.z);
        const auto x0 = static_cast<int64_t>(std::floor(minWorld.x * scale));
        const auto x1 = static_cast<int64_t>(std::floor(maxWorld.x * scale));
        const auto y0 = static_cast<int64_t>(std::floor(minWorld.y * scale));
        const auto y1 = static_cast<int64_t>(std::floor(maxWorld.y * scale));
        if ((x1 - x0 + 1) * (y1 - y0 + 1) > 16) return 0;
        for (int64_t tx = x0; tx <= x1; ++tx) {
            for (int64_t ty = y0; ty <= y1; ++ty) {
                const uint64_t mk = key(tx, ty);
                if (level.tiles.contains(mk)) {
                    mix(1);
                    mix(level.z);
                    mix(mk);
                }
            }
        }
    }
    bool fullCover = false;
    for (const auto& level : levels) {
        const double scale = static_cast<double>(1u << level.z);
        const auto x0 = static_cast<int64_t>(std::floor(minWorld.x * scale));
        const auto x1 = static_cast<int64_t>(std::floor(maxWorld.x * scale));
        const auto y0 = static_cast<int64_t>(std::floor(minWorld.y * scale));
        const auto y1 = static_cast<int64_t>(std::floor(maxWorld.y * scale));
        if ((x1 - x0 + 1) * (y1 - y0 + 1) > 16) return 0;
        bool levelCoversAll = true;
        for (int64_t tx = x0; tx <= x1; ++tx) {
            for (int64_t ty = y0; ty <= y1; ++ty) {
                const uint64_t tk = key(tx, ty);
                const auto found = level.tiles.find(tk);
                if (found != level.tiles.end()) {
                    mix(2);
                    mix(level.z);
                    mix(tk);
                    mix(reinterpret_cast<uintptr_t>(found->second->grid.get()));
                } else {
                    levelCoversAll = false;
                }
            }
        }
        fullCover = fullCover || levelCoversAll;
    }
    if (!fullCover) return 0;
    return h ? h : 1;
}

std::optional<LatLng> pickTerrainSurface(const TransformState& state,
                                         const ScreenCoordinate& pixel,
                                         const std::function<std::optional<double>(const LatLng&)>& elevationAt,
                                         double maxElevation) {
    // TransformState unprojects y-up screen points; queries and the platform views hand us y-down
    ScreenCoordinate flipped = pixel;
    flipped.y = state.getSize().height - pixel.y;
    const auto camera = state.getFreeCameraOptions().getLocation();
    if (!camera || camera->altitude <= 0.0) {
        return std::nullopt;
    }
    // Terrain height (exaggerated metres, the projection's z unit) where the ray crosses the
    // horizontal plane at `planeHeight`
    const auto surfaceHeightAt = [&](double planeHeight, LatLng& out) {
        out = state.screenCoordinateToLatLng(flipped, planeHeight);
        return elevationAt(out).value_or(0.0);
    };
    constexpr int steps = 64;
    // Nothing is higher than the highest terrain, so start just above it, unless the camera is lower
    const double top = std::min(camera->altitude * 0.999, maxElevation + 1.0);
    if (top <= 0.0) {
        return std::nullopt; // no terrain above sea level
    }
    double above = top; // last plane height known to be above the surface
    LatLng probe;
    if (surfaceHeightAt(above, probe) >= above) {
        return std::nullopt; // camera inside the terrain
    }
    for (int i = 1; i <= steps; ++i) {
        const double h = top * (1.0 - static_cast<double>(i) / steps);
        if (surfaceHeightAt(h, probe) < h) {
            above = h;
            continue;
        }
        // Crossed between `above` and `h`: bisect onto the surface
        double below = h;
        for (int j = 0; j < 8; ++j) {
            const double mid = 0.5 * (above + below);
            if (surfaceHeightAt(mid, probe) < mid) {
                above = mid;
            } else {
                below = mid;
            }
        }
        return state.screenCoordinateToLatLng(flipped, 0.5 * (above + below), LatLng::Wrapped);
    }
    return std::nullopt;
}

} // namespace mln
