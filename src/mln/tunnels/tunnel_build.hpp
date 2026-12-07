#pragma once

#include <mln/terrain/footprint_carve.hpp>
#include <mln/terrain/road_beds.hpp>
#include <mln/tunnels/portal_mesh.hpp>

#include <string>
#include <utility>
#include <vector>

namespace mln {
namespace tunnels {

/// Zoom the portals are drawn from; below it the flat tunnels stay
constexpr double minZoom = 15;
/// Zoom the cut tiles are read at
constexpr uint8_t cutZoom = 14;
/// How far past the view the cuts are read, in tiles at `cutZoom`, so a cut reaching into it from beside is known
constexpr double cutPad = 0.15;
/// How far, in mercator units, the view's centre moves before the meshes are built about it again
constexpr double rebase = 1e-3;
/// The coarsest elevation tile a cut carves into cleanly (the web's fine terrain maxzoom less one); coarser, the
/// floor blurs into a ramp across the mouth
constexpr uint8_t carvedZoom = 17;
/// Its name among the terrain carver's owners, ranked after the landmarks' fills so a cut is carved into filled
/// ground
constexpr const char* carverOwner = "tunnels";
constexpr int carverRank = 1;

struct TunnelColors {
    Rgb surface;
    Rgb concrete;
    Rgb parapet;
};

/// Each cut's vertices in the floor mesh, and its ends, to show it wherever the terrain there is too coarse to carve
struct FloorRange {
    std::size_t from;
    std::size_t to;
    std::array<Point, 2> ends;
};

struct BuiltTunnels {
    PortalMesh mesh;
    std::vector<FloorRange> floors;
    /// What the cuts carve into the terrain, by key, in the order carved; heights in metres, unexaggerated
    std::vector<std::pair<std::string, terrain::Footprint>> footprints;
};

/// The ground carved for a cut: down to the floor between its walls, out to just behind the headwall's face, and to
/// each wall's top beside them, banking up past its coping; and filled over the bore behind the headwall
std::vector<terrain::Footprint> carvingFor(const ServedCut&);

/// The ground behind a wall joining two headwalls, filled up to its top and banking down away from it
terrain::Footprint backfill(const HeadwallJoin&, const Point& origin, double exaggeration);

/// The portals of every cut about `origin`, exaggerated, with what they carve: the road beds filled first, so a cut
/// opening off one is carved into it
BuiltTunnels buildTunnels(const std::vector<ServedCut>&,
                          const Point& origin,
                          double exaggeration,
                          const TunnelColors&,
                          const std::vector<terrain::ServedBed>& beds = {});

/// The floors with an end on no elevation tile both fine enough and carved with the current carvings
std::vector<FloorRange> exposedFloors(const std::vector<FloorRange>&, const std::vector<terrain::Bounds>& carvedTiles);

} // namespace tunnels
} // namespace mln
