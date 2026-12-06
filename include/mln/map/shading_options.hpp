#pragma once

#include <array>
#include <cstdint>
#include <optional>

namespace mln {

/// The built-in facades the shaded walls are drawn with (the web app's `facadeWallShader`): soft glass bands, a look per
/// kind of building (`fill-extrusion-facade-style`), and at night a share of the buildings lit, spilling light on the
/// ground round them. Colours are sRGB 0–1.
struct FacadeOptions {
    std::array<float, 3> glass{0.55f, 0.7f, 0.86f};
    /// How much of the glass is its own colour rather than the wall's.
    float glassMix = 0.6f;
    /// 1 lights windows; 0 by day.
    float night = 0.0f;
    std::array<float, 3> windowLight{1.0f, 0.82f, 0.56f};
    float windowGlow = 1.0f;
    /// Multiplies every kind's share of lit buildings.
    float litScale = 0.0f;

    bool operator==(const FacadeOptions& other) const {
        return glass == other.glass && glassMix == other.glassMix && night == other.night &&
               windowLight == other.windowLight && windowGlow == other.windowGlow && litScale == other.litScale;
    }
    bool operator!=(const FacadeOptions& other) const { return !(*this == other); }
};

/// The map's shading of the extrusions that cast (`fill-extrusion-cast-shadows`): a sun shadow map, a ground occlusion
/// and a lamplight map. The web fork's `ShadingOptions`, with its defaults; every field may change between frames.
struct ShadingOptions {
    bool enabled = true;
    /// Shading is off below `minZoom`; the occlusion's radius runs between the two.
    double minZoom = 14;
    double maxZoom = 20;
    /// How dark a wall's foot is, and the share of the wall the darkening reaches up (at least 0.01).
    float strength = 0.5f;
    float band = 1.0f;
    /// The roofline edge's darkness, and its width in device pixels.
    float edge = 0.0f;
    float edgeWidth = 1.5f;
    /// The walls' facades; none draws plain walls.
    std::optional<FacadeOptions> facades;
    bool sunShadows = true;
    bool groundOcclusion = true;
    /// How much of the shadows and occlusion shows, 0 to 1; 0 or less draws neither.
    float visibility = 1.0f;
    /// Pitches in degrees over which the visibility eases in (smoothstep), or none for no pitch dependence: the web
    /// app's "when tilted" shadows pass `visibility = pitch => shadowStrength(mode, pitch)`.
    std::optional<std::array<double, 2>> visibilityPitchRamp;
    /// Below 1 the ground effects thin with the extrusions over them.
    float opacity = 1.0f;
    /// The tallest caster, metres.
    float sunCeiling = 400.0f;
    /// A shadow's length as a multiple of its caster's height.
    float heightScale = 0.38f;
    /// A shadow's darkness on the ground; 0.001 or less draws no sun map.
    float shadowAlpha = 0.35f;
    /// The ground-plane direction a shadow falls, +x east and +y north.
    std::array<float, 2> shadowOffset{-0.5f, 0.5f};
    std::array<float, 3> shadowColor{0.0f, 0.0f, 0.0f};
    /// Wall tint facing the light and turned from it.
    std::array<float, 3> sunTint{1.0f, 1.0f, 1.0f};
    std::array<float, 3> skyTint{1.0f, 1.0f, 1.0f};
    /// How much lighter a wall is at its top than its foot, and a roof than the walls.
    float wallRise = 0.0f;
    float roofLift = 0.0f;
    /// Zoom levels past `minZoom` the ground effects ramp in over.
    float fadeZoom = 1.2f;
    /// The occlusion looking straight down, as a share, reaching 1 by `topDownPitch` degrees.
    float topDownOpacity = 0.5f;
    float topDownPitch = 25.0f;
    /// The occlusion's radius in device pixels at `minZoom` and `maxZoom`, and its strength (0 or less: none).
    float aoRadiusMin = 30.0f;
    float aoRadiusMax = 120.0f;
    float aoIntensity = 0.8f;
    /// Texels on a side of the sun's depth map.
    uint32_t shadowMapSize = 2048;
    /// How much of the lamplight shows, 0 for none: a night's lever.
    float lightIntensity = 0.0f;
    /// The colour lit buildings spill, the metres it is softened over, and the metres up a wall it fades over.
    std::array<float, 3> spillColor{1.0f, 0.8f, 0.55f};
    float lightBlur = 3.0f;
    float lightHeight = 6.0f;

    bool operator==(const ShadingOptions& o) const {
        return enabled == o.enabled && minZoom == o.minZoom && maxZoom == o.maxZoom && strength == o.strength &&
               band == o.band && edge == o.edge && edgeWidth == o.edgeWidth && facades == o.facades &&
               sunShadows == o.sunShadows && groundOcclusion == o.groundOcclusion && visibility == o.visibility &&
               visibilityPitchRamp == o.visibilityPitchRamp && opacity == o.opacity && sunCeiling == o.sunCeiling &&
               heightScale == o.heightScale && shadowAlpha == o.shadowAlpha && shadowOffset == o.shadowOffset &&
               shadowColor == o.shadowColor && sunTint == o.sunTint && skyTint == o.skyTint &&
               wallRise == o.wallRise && roofLift == o.roofLift && fadeZoom == o.fadeZoom &&
               topDownOpacity == o.topDownOpacity && topDownPitch == o.topDownPitch &&
               aoRadiusMin == o.aoRadiusMin && aoRadiusMax == o.aoRadiusMax && aoIntensity == o.aoIntensity &&
               shadowMapSize == o.shadowMapSize && lightIntensity == o.lightIntensity &&
               spillColor == o.spillColor && lightBlur == o.lightBlur && lightHeight == o.lightHeight;
    }
    bool operator!=(const ShadingOptions& other) const { return !(*this == other); }
};

} // namespace mln
