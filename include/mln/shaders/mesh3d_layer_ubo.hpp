#pragma once

#include <mln/shaders/shader_defines.hpp>

#include <array>

namespace mln {
namespace shaders {

/// One drawable of a `mesh-3d` layer: a tile's part, or the quad that clears the depth around the mesh.
struct alignas(16) Mesh3DDrawableUBO {
    /*  0 */ std::array<float, 16> matrix; // clip from the tile's metres east, south and up of its anchor
    /* 64 */ std::array<float, 4> color;   // the material's base colour factor
    /* 80 */ std::array<float, 4> params;  // x: 1 for the depth-clearing quad, whose positions are clip x and y
    /* 96 */
};
static_assert(sizeof(Mesh3DDrawableUBO) == 6 * 16);

#if MLN_RENDER_BACKEND_VULKAN
#define mesh3dEnumValue(packed, unpacked) unpacked
#else
#define mesh3dEnumValue(packed, unpacked) packed
#endif

enum {
    idMesh3DDrawableUBO = mesh3dEnumValue(drawableReservedUBOCount, drawableUBOStartId),
    mesh3dUBOCount
};

#undef mesh3dEnumValue

static_assert(mesh3dUBOCount <= maxUBOCountPerShader);

enum {
    idMesh3DPositionVertexAttribute,
    idMesh3DUVVertexAttribute,
    mesh3dVertexAttributeCount
};
static_assert(mesh3dVertexAttributeCount <= maxAttributeCountPerShader);

enum {
    idMesh3DImageTexture,
    mesh3dTextureCount
};
static_assert(mesh3dTextureCount <= maxTextureCountPerShader);

} // namespace shaders
} // namespace mln
