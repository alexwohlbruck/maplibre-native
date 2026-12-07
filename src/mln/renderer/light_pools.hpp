#pragma once

#include <mln/gfx/drawable.hpp>
#include <mln/shaders/shading_ubo.hpp>

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace mln {

namespace gfx {
class Context;
class VertexVectorBase;
} // namespace gfx

/// Soft discs of light (the web's `LightPools`): lamps' pools drawn from overhead into the shading's lamplight, or
/// their glows facing the camera in the main pass. Shared by the object and landmark layers.
namespace light_pools {

/// Floats per pool in a packed list: centre in the frame the pools are drawn in, radius, linear colour
inline constexpr std::size_t poolFloats = 7;

/// One instance per pool, from a packed list
std::shared_ptr<gfx::VertexVectorBase> instances(const std::vector<float>& packed);

/// A drawable of every pool in `instances`: additive, no culling; a glow tests depth without writing it, a pool on
/// the ground ignores depth
std::unique_ptr<gfx::Drawable> build(gfx::Context&,
                                     const gfx::ShaderProgramBasePtr&,
                                     const std::string& name,
                                     const std::shared_ptr<gfx::VertexVectorBase>& instances,
                                     bool glow);

/// Writes the pools into a drawable `build` made, drawing as many as there now are; false, leaving it as it was, when
/// there are none
bool refill(gfx::Drawable&, const std::vector<float>& packed);

/// `matrix` takes the pools' frame to clip, `local` (three padded columns) their centres into it, `scale` their radii;
/// `billboard` is zero for pools on the ground
shaders::LightPoolUBO uniforms(const std::array<float, 16>& matrix,
                               const std::array<float, 12>& local,
                               float scale,
                               std::array<float, 2> billboard = {0, 0});

/// Clip units a mercator unit spans across and up the view, whatever its depth (the web's `billboardScale`): `fov`
/// is the vertical field of view in radians
std::array<float, 2> billboardScale(double zoom, double fov, double width, double height);

/// The share of a lamp's pool that reaches the ground from a deck or lawn `raised` metres over it
double groundShare(double raised);

inline constexpr std::array<float, 12> identityLocal{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};

} // namespace light_pools
} // namespace mln
