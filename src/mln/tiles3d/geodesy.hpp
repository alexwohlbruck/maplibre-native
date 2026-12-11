#pragma once

#include <array>

namespace mln {
namespace tiles3d {

using Vec3 = std::array<double, 3>;
/// Column-major, as glTF and 3D Tiles write them.
using Mat4 = std::array<double, 16>;

struct Geodetic {
    double lng = 0; // degrees
    double lat = 0; // degrees
    double height = 0; // metres above the WGS84 ellipsoid
};

Vec3 toEcef(const Geodetic&);
Geodetic toGeodetic(const Vec3& ecef);

/// MapLibre's Mercator world, 0–1 on both axes, y down.
std::array<double, 2> mercator(double lng, double lat);
std::array<double, 2> lngLatOfMercator(double x, double y);
/// Mercator units in a metre on the ground at a latitude.
double perMetreAt(double lat);

Mat4 identity();
Mat4 multiply(const Mat4& a, const Mat4& b);
Vec3 transformPoint(const Mat4&, const Vec3&);
Vec3 transformDirection(const Mat4&, const Vec3&);
/// glTF is y-up; 3D Tiles content is z-up (the 3D Tiles spec's axis correction).
Mat4 yUpToZUp();

double dot(const Vec3&, const Vec3&);
double length(const Vec3&);

} // namespace tiles3d
} // namespace mln
