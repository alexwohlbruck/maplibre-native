#pragma once

#include <mln/tile/tile_id.hpp>
#include <mln/util/geometry.hpp>

#include <functional>
#include <set>
#include <string>
#include <vector>

namespace mln {

/// An area whose symbols, for a set of layers, are left out at placement (Map::setSymbolClip): a symbol is
/// clipped when its anchor lies in one of the polygons, by the rule of the `within` expression. Changing it
/// costs a placement, never a tile reload.
class SymbolClip {
public:
    struct ClipPolygon {
        double minX, minY, maxX, maxY;
        /// Each ring in mercator units, 0..1
        std::vector<std::vector<Point<double>>> rings;
    };

    /// Tests points in tile units, of the tile the tester was made for
    using Tester = std::function<bool(const std::vector<Point<double>>&)>;

    /// `area` in longitude and latitude; anything but a Polygon or MultiPolygon clips nothing
    SymbolClip(std::vector<std::string> layerIDs, const Geometry<double>& area);

    /// Null when the clip leaves the tile's symbols alone, so the common case costs nothing per symbol.
    /// `bucketLayerIDs` are every layer drawing the bucket: naming one of them clips them all.
    Tester tester(const std::vector<std::string>& bucketLayerIDs, const CanonicalTileID&) const;

    const std::set<std::string>& getLayerIDs() const { return layerIDs; }
    const std::vector<ClipPolygon>& getPolygons() const { return polygons; }

    /// Whether every point is in the polygon and no segment crosses one of its edges
    static bool holds(const ClipPolygon&, const std::vector<Point<double>>& points);

private:
    std::set<std::string> layerIDs;
    std::vector<ClipPolygon> polygons;
};

} // namespace mln
