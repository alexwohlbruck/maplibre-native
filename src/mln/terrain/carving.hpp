#pragma once

#include <mln/tile/tile_id.hpp>

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace mln {
namespace terrain {

/// A point in mercator units, 0..1 with y running south
using Point = std::array<double, 2>;

/// An area in mercator units
struct Bounds {
    double minX;
    double minY;
    double maxX;
    double maxY;

    bool meets(const Bounds& other) const {
        return minX <= other.maxX && other.minX <= maxX && minY <= other.maxY && other.minY <= maxY;
    }
    /// Whether this spans `other`, give or take `slack`
    bool covers(const Bounds& other, double slack = 0) const {
        return minX <= other.minX + slack && minY <= other.minY + slack && maxX >= other.maxX - slack &&
               maxY >= other.maxY - slack;
    }
    bool operator==(const Bounds&) const = default;
};

/// Metres per mercator unit at a mercator y
double metresPerUnit(double y);

/// The bounds of some points, grown by `metres` (measured at the first point)
Bounds boundsOf(const std::vector<Point>& points, double metres = 0);

/// The mercator area of a tile
Bounds tileBounds(const CanonicalTileID&);

/// Whether a tile covers any of these areas, so carving there changes it
bool tileUnder(const CanonicalTileID&, const std::vector<Bounds>& areas);

/// One tile's elevation pixels, `dim` a side, each at its top-left corner, with `border` more round them
class Elevation {
public:
    virtual ~Elevation() = default;
    virtual int32_t dim() const = 0;
    virtual int32_t border() const = 0;
    virtual double get(int32_t x, int32_t y) const = 0;
    virtual void set(int32_t x, int32_t y, double metres) = 0;
};

/// Something carved into the ground: where it reaches, and how it changes a tile there
class Carving {
public:
    explicit Carving(const Bounds& bounds_)
        : bounds(bounds_) {}
    virtual ~Carving() = default;

    /// Whether the tile changed
    virtual bool carve(Elevation&, const CanonicalTileID&) const = 0;

    const Bounds bounds;
};

using CarvingPtr = std::shared_ptr<const Carving>;

} // namespace terrain
} // namespace mln
