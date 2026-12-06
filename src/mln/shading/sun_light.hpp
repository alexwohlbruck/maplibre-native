#pragma once

#include <array>
#include <cstdint>

namespace mln {
namespace shading {

/// Column-major 4×4, in doubles: mercator (x and y 0–1, z in mercator units) in, clip out.
using Mat4 = std::array<double, 16>;

/// a × b.
Mat4 multiply(const Mat4& a, const Mat4& b);

/// A vector tile's own units (8192 a side, z in metres) to mercator.
Mat4 tileToMercator(uint8_t z, uint32_t x, uint32_t y, int32_t wrap, double perMetre);

/// Mercator units to a metre at a mercator y.
double perMetreAt(double y);

/// A square of ground, mercator: its centre and half its side.
struct Region {
    double x = 0;
    double y = 0;
    double half = 0;
    bool operator==(const Region&) const = default;
};

/// The square that covers `half` around a point and stays put while the point moves a little: its size rounded up to
/// a half power of two and its centre to a grid a quarter of that.
Region steadyRegion(double x, double y, double half);

/// The unit square, 0 to 1, onto a region of flat ground.
Mat4 regionQuad(const Region&);

/// A region seen from straight overhead, filling the clip square; heights are dropped.
Mat4 overheadMatrix(const Region&);

/// Clip space, −1 to 1, to texture coordinates.
extern const Mat4 clipToUV;

/// How high across the light the shadow map reaches, metres above the floor.
double coveredHeight(double span, double ceiling);

struct SunView {
    Region region;
    /// Which way the light travels, east, north, up.
    std::array<double, 3> toward{};
    /// The ground's height, metres.
    double floor = 0;
    /// The tallest caster, metres above the floor.
    double ceiling = 0;
    /// Texels on a side of the shadow map.
    uint32_t size = 0;
};

struct SunLight {
    Mat4 light{};
    double perMetre = 0;
    double depthPerMetre = 0;
    /// Metres a texel spans across the light, its longer side.
    double texelMetres = 0;
};

/// The sun's view of a region: an orthographic box down the light, around the ground and everything on it.
SunLight sunLightMatrix(const SunView&);

} // namespace shading
} // namespace mln
