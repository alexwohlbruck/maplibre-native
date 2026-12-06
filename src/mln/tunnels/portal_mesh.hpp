#pragma once

#include <mln/tunnels/mesh.hpp>
#include <mln/util/feature.hpp>

#include <functional>
#include <optional>
#include <string>

namespace mln {
namespace tunnels {

/// The geometry of road tunnels' portals (the web's `portal-mesh.ts`): the cut leading down to each portal, a ramp
/// between retaining walls, the headwall over the opening and the first stretch of the bore going dark. Positions in
/// mercator units relative to an origin, heights in metres as drawn.

enum class BoreKind : uint8_t {
    Road,
    Path,
    Rail
};

/// The kerb between a carriageway and the wall beside it, in metres
constexpr double kerb = 0.6;
/// How far past each wall its top runs, in metres
constexpr double margin = 0.9;
/// How deep the headwall's top runs back over the bore, in metres
constexpr double headwallDepth = 3;
/// How far into a bore it is drawn, in metres
constexpr double boreDrawn = 15;

struct Cut {
    /// Road height at each vertex
    std::vector<double> floor;
    /// Height of the top of the left and right walls at each vertex up to the portal
    std::array<std::vector<double>, 2> walls;
    /// The vertex the cut opens at: out from it, the road runs at grade
    std::size_t open;
    /// The top of the headwall over the portal
    double crown;
    /// Clear height inside the bore
    double headroom;
    /// The lowest ground at either side of the portal, which the headwall stands down to
    double base;
};

/// A portal's cut as served: its line from just before the cut opens, through the portal (`at`), into the bore.
/// `cover` is the ground over the bore from the portal in, one value a vertex; `under` an underpass, whose headwall
/// is the edge of the street or building over it; `shared` the cut leading the portals beside it, which share one
/// headwall.
struct ServedCut {
    std::string key;
    std::vector<Point> points;
    std::size_t at;
    std::array<double, 2> edges;
    Cut cut;
    BoreKind kind;
    std::optional<Point> face;
    std::vector<std::array<double, 2>> piers;
    std::optional<std::vector<double>> cover;
    bool under;
    std::optional<std::string> shared;
};

/// A cut from a `tunnel_cuts` tile feature's properties, or nullopt for one that does not hold together
std::optional<ServedCut> parseCut(const PropertyMap&);

/// A line cut short `metres` along it
std::vector<Point> truncate(const std::vector<Point>& points, double metres);

struct PortalColors {
    Rgb surface;
    Rgb concrete;
    Rgb parapet;
    Rgb bore;
};

struct PortalMesh {
    /// The retaining walls and the headwall, standing in the cut carved into the terrain
    Mesh walls;
    /// The opening in the headwall, through which the bore is drawn
    Mesh mouth;
    /// Over each cut at its walls' tops, and the floor beneath: the walls are drawn again inside the lid, over the
    /// floor, so the terrain cannot cover their feet
    Mesh lid;
    Mesh floor;
    /// The bore going dark, drawn only through its mouth
    Mesh bore;
};

struct HeadwallFrame {
    Point heading;
    double scale;
    /// The point on the headwall's face `metres` left of the centreline, relative to the origin
    std::function<Point(double metres)> onFace;
    std::array<Point, 2> corners;
};

/// Where a portal's headwall stands, relative to `origin`: along a wall mapped across the bore, else square to it
HeadwallFrame headwallFrame(const std::vector<Point>& points,
                            std::size_t at,
                            const std::array<double, 2>& edges,
                            const Point& origin,
                            const std::optional<Point>& face);

/// The triangles of one portal, relative to `origin`, heights as drawn (exaggeration applied). `edges` are the
/// carriageway's; `through` draws the whole bore, for an underpass seen through from end to end.
void portalMesh(const std::vector<Point>& points,
                std::size_t at,
                const std::array<double, 2>& edges,
                const Cut& cut,
                const Point& origin,
                const PortalColors& colors,
                PortalMesh& out,
                const std::optional<Point>& face = std::nullopt,
                const std::vector<std::array<double, 2>>& piers = {},
                bool through = false);

/// A headwall to be joined to its neighbours': its outer corners, heading, top and foot, heights as drawn
struct Headwall {
    std::array<Point, 2> corners;
    Point heading;
    double scale;
    double top;
    double foot;
};

/// A wall joining two headwalls, relative to the origin: the way its back faces and its top in metres
struct HeadwallJoin {
    Point from;
    Point to;
    Point behind;
    double top;
};

/// One wall between neighbouring portals' headwalls, from each one's nearer corner to the other's, so portals side by
/// side stand in one headwall. Returns each wall, for the ground behind it to be filled.
std::vector<HeadwallJoin> joinHeadwalls(const std::vector<Headwall>& walls, const PortalColors&, PortalMesh& out);

} // namespace tunnels
} // namespace mln
