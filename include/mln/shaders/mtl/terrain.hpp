#pragma once

#include <mln/shaders/terrain_layer_ubo.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/mtl/shader_program.hpp>
#include <mln/shaders/mtl/shading.hpp>

namespace mln {
namespace shaders {

constexpr auto terrainShaderPrelude = MLN_SHADING_MSL_PRELUDE R"(

enum {
    idTerrainDrawableUBO = idDrawableReservedVertexOnlyUBO,
    idTerrainTilePropsUBO = idDrawableReservedFragmentOnlyUBO,
    idTerrainEvaluatedPropsUBO = drawableReservedUBOCount,
    idTerrainShadingUBO,
    terrainUBOCount
};

struct alignas(16) TerrainDrawableUBO {
    /*  0 */ float4x4 matrix;
    /* 64 */ float4 dem_coords;
    /* 80 */ float skirt_edges; // edges with a neighbor tile: north 1, east 2, south 4, west 8
    /* 84 */ float relief_unit_metres;
    /* 88 */ float relief_intensity;
    /* 92 */ float pad1;
    /* 96 */ float4 relief; // the light's unit direction in tile space, and the relief's strength
    /* 112 */ float4x4 sun_matrix; // the shading's sun view, and its ground texture, from the tile
    /* 176 */ float4x4 occlusion_matrix;
    /* 240 */
};
static_assert(sizeof(TerrainDrawableUBO) == 15 * 16, "wrong size");

struct alignas(16) TerrainTilePropsUBO {
    /*  0 */ float2 dem_tl;
    /*  8 */ float dem_scale;
    /* 12 */ float pad1;
    /* 16 */
};
static_assert(sizeof(TerrainTilePropsUBO) == 16, "wrong size");

/// Evaluated properties that do not depend on the tile
struct alignas(16) TerrainEvaluatedPropsUBO {
    /*  0 */ float4 unpack; // DEM unpack vector for the source's encoding
    /* 16 */ float exaggeration;
    /* 20 */ float elevation_offset;
    /* 24 */ float pad1;
    /* 28 */ float pad2;
    /* 32 */ float4 haze_color; // distance haze, premultiplied; clear when there is none
    /* 48 */ float2 haze_ramp;  // haze = clamp(x - y / view depth, 0, 1)^2
    /* 56 */ float pad3;
    /* 60 */ float pad4;
    /* 64 */ float4 horizon_haze_color; // premultiplied; the ground hazes into it toward the horizon
    /* 80 */ float4 backdrop; // premultiplied; what the drape is laid on
    /* 96 */
};
static_assert(sizeof(TerrainEvaluatedPropsUBO) == 96, "wrong size");

// The web's relief normal: central differences of the bilinear height 128 tile units either side (FORK.md)
float relief_shade(float2 pos, texture2d<float, access::sample> dem, sampler demSampler,
                   device const TerrainDrawableUBO& drawable, device const TerrainEvaluatedPropsUBO& props) {
    const float reach = 128.0;
    const float4 coords = drawable.dem_coords;
    const float dx = get_elevation(pos + float2(reach, 0.0), dem, demSampler, coords, props.unpack, coords.w, props.exaggeration, 1.0) -
                     get_elevation(pos - float2(reach, 0.0), dem, demSampler, coords, props.unpack, coords.w, props.exaggeration, 1.0);
    const float dy = get_elevation(pos + float2(0.0, reach), dem, demSampler, coords, props.unpack, coords.w, props.exaggeration, 1.0) -
                     get_elevation(pos - float2(0.0, reach), dem, demSampler, coords, props.unpack, coords.w, props.exaggeration, 1.0);
    const float3 n = normalize(float3(-dx, -dy, 2.0 * reach * drawable.relief_unit_metres));
    const float floor_light = 1.0 - drawable.relief_intensity;
    const float slope = mix(floor_light, 1.0, clamp(dot(n, drawable.relief.xyz), 0.0, 1.0));
    const float level = mix(floor_light, 1.0, clamp(drawable.relief.z, 0.0, 1.0));
    return clamp(mix(1.0, slope / max(level, 0.05), drawable.relief.w), 0.3, 1.5);
}

)";

template <>
struct ShaderSource<BuiltIn::TerrainShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "TerrainShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 1> attributes;
    static constexpr std::array<AttributeInfo, 0> instanceAttributes{};
    static const std::array<TextureInfo, 5> textures;

    static constexpr auto prelude = terrainShaderPrelude;
    static constexpr auto source = R"(

struct VertexStage {
    short4 pos [[attribute(0)]]; // xy = tile position, z = skirt flag (1 = skirt)
};

struct FragmentStage {
    float4 position [[position, invariant]];
    float2 uv;
    float elevation;
    float depth; // view depth, for the distance haze
    float horizon_distance; // over the camera-to-centre distance
    float relief;
    float4 sun;
    float2 occlusion;
};

FragmentStage vertex vertexMain(thread const VertexStage vertx [[stage_in]],
                                device const GlobalPaintParamsUBO& paintParams [[buffer(idGlobalPaintParamsUBO)]],
                                device const uint32_t& uboIndex [[buffer(idGlobalUBOIndex)]],
                                device const TerrainDrawableUBO* drawableVector [[buffer(idTerrainDrawableUBO)]],
                                device const TerrainEvaluatedPropsUBO& props [[buffer(idTerrainEvaluatedPropsUBO)]],
                                texture2d<float, access::sample> demTexture [[texture(0)]],
                                sampler demSampler [[sampler(0)]]) {

    device const TerrainDrawableUBO& drawable = drawableVector[uboIndex];

    // The mesh was generated with coordinates from 0 to EXTENT (8192)
    float2 pos = float2(vertx.pos.xy);
    float2 uv = pos / 8192.0;

    // Decode the 4 surrounding DEM texels once and share them between elevation and relief shading.
    const float2 coord = (pos * drawable.dem_coords.x + drawable.dem_coords.yz) * drawable.dem_coords.w + 1.5;
    const float2 f = fract(coord);
    const int2 c = int2(floor(coord));
    const int2 hi = int2(demTexture.get_width(), demTexture.get_height()) - 1;
    const float tl = dem_texel(demTexture, clamp(c, int2(0), hi), props.unpack);
    const float tr = dem_texel(demTexture, clamp(c + int2(1, 0), int2(0), hi), props.unpack);
    const float bl = dem_texel(demTexture, clamp(c + int2(0, 1), int2(0), hi), props.unpack);
    const float br = dem_texel(demTexture, clamp(c + int2(1, 1), int2(0), hi), props.unpack);
    const float elevation = mix(mix(tl, tr, f.x), mix(bl, br, f.x), f.y) * props.exaggeration;

    // Skirt vertices hang below the surface by elevation_offset, forming a curtain
    // that hides the cracks between neighbouring tiles at different zoom levels
    // (maplibre-gl-js u_ele_delta). pos.z carries the skirt flag. A skirt vertex on an edge with no
    // neighbor tile stays on the surface, so a corner hangs only where both of its edges have one.
    const int edges = int(drawable.skirt_edges);
    const bool bare = (pos.y == 0.0 && (edges & 1) == 0) || (pos.x == 8192.0 && (edges & 2) == 0) ||
                      (pos.y == 8192.0 && (edges & 4) == 0) || (pos.x == 0.0 && (edges & 8) == 0);
    const float ele_delta = (float(vertx.pos.z) == 1.0 && !bare) ? props.elevation_offset : 0.0;
    float4 position = drawable.matrix * float4(pos.x, pos.y, elevation - ele_delta, 1.0);

    return {
        .position  = position,
        .uv        = uv,
        .elevation = elevation,
        .depth     = position.w,
        .horizon_distance = position.w / paintParams.camera_to_center_distance,
        .relief = drawable.relief.w > 0.0 ? relief_shade(pos, demTexture, demSampler, drawable, props) : 1.0,
        .sun = drawable.sun_matrix * float4(pos, elevation, 1.0),
        .occlusion = (drawable.occlusion_matrix * float4(pos, 0.0, 1.0)).xy,
    };
}

half4 fragment fragmentMain(FragmentStage in [[stage_in]],
                            device const TerrainEvaluatedPropsUBO& props [[buffer(idTerrainEvaluatedPropsUBO)]],
                            device const ShadingUBO& shading [[buffer(idTerrainShadingUBO)]],
                            texture2d<float, access::sample> mapTexture [[texture(1)]],
                            sampler mapSampler [[sampler(1)]],
                            depth2d<float, access::sample> sunMap [[texture(2)]],
                            sampler sunSampler [[sampler(2)]],
                            texture2d<float, access::sample> occlusionMap [[texture(3)]],
                            sampler occlusionSampler [[sampler(3)]],
                            texture2d<float, access::sample> lightsMap [[texture(4)]],
                            sampler lightsSampler [[sampler(4)]]) {
#if defined(OVERDRAW_INSPECTOR)
    return half4(1.0);
#endif

    // Sample the map texture (render-to-texture output) for the surface color.
    // The drape RTT is rendered with the core's GL-convention projection. On Vulkan
    // (NDC Y-down) that stores the RTT already flipped, so its terrain shader samples
    // 1.0 - uv.y. Metal's NDC is Y-up, so the RTT is stored upright and the V must NOT
    // be flipped here - sampling 1.0 - uv.y flips the draped map vertically (north/south
    // swapped about the view). Sample uv.y directly on Metal.
    float4 color = mapTexture.sample(mapSampler, float2(in.uv.x, in.uv.y));
    color.rgb *= in.relief;
    // Laid over the drape as over everything draped on it: the drape is premultiplied
    const float4 shade = ground_shade(in.sun, in.occlusion, shading, sunMap, sunSampler, occlusionMap, occlusionSampler,
                                      lightsMap, lightsSampler);
    color.rgb = color.rgb * (1.0 - shade.a) + shade.rgb * color.a;

    // Distance haze: past where it begins the ground fades toward the haze color, as gl-js's terrain fog
    // does, to the full color (its alpha) where it ends (the ramp is TerrainLayerTweaker's). A zero
    // ramp leaves the drape as it is.
    float haze = clamp(props.haze_ramp.x - props.haze_ramp.y / max(in.depth, 1e-6), 0.0, 1.0);
    haze *= haze;
    color.rgb = color.rgb * (1.0 - props.haze_color.a * haze) + props.haze_color.rgb * (color.a * haze);

    // The draped ground carries flat lines, which cannot fade on their own: the whole surface hazes instead
    color = mix(props.horizon_haze_color, color, horizon_fade(in.horizon_distance));
    // Where the drape is empty, the sky's fog drawn under the map shows through, as it would blended
    color += props.backdrop * (1.0 - color.a);
    return half4(color);
}
)";
};

} // namespace shaders
} // namespace mln
