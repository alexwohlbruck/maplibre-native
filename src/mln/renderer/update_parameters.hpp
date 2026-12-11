#pragma once

#include <mln/map/globe_sky.hpp>
#include <mln/map/vehicle_puck.hpp>
#include <mln/map/mode.hpp>
#include <mln/map/render_quality.hpp>
#include <mln/util/subdivision_granularity.hpp>
#include <mln/map/shading_options.hpp>
#include <mln/map/transform_state.hpp>
#include <mln/style/light.hpp>
#include <mln/style/sky.hpp>
#include <mln/style/terrain.hpp>
#include <mln/style/image.hpp>
#include <mln/style/source.hpp>
#include <mln/style/layer.hpp>
#include <mln/text/glyph.hpp>
#include <mln/util/chrono.hpp>
#include <mln/util/color.hpp>
#include <mln/util/feature.hpp>
#include <mln/util/geo.hpp>
#include <mln/util/immutable.hpp>

#include <numbers>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <mapbox/std/weak.hpp>

namespace mln {

class AnnotationManager;
class FileSource;
class SymbolClip;

class UpdateParameters {
public:
    const bool styleLoaded;
    const MapMode mode;
    const float pixelRatio;
    const MapDebugOptions debugOptions;
    const TimePoint timePoint;
    const TransformState transformState;

    const std::string glyphURL;
    std::shared_ptr<FontFaces> fontFaces;
    const bool spriteLoaded;
    const style::TransitionOptions transitionOptions;
    const Immutable<style::Light::Impl> light;
    const std::optional<Immutable<style::Terrain::Impl>> terrain;
    // The style's sky, drawn above the horizon in Mercator
    const std::optional<style::Sky> sky;
    const Immutable<std::vector<Immutable<style::Image::Impl>>> images;
    const Immutable<std::vector<Immutable<style::Source::Impl>>> sources;
    const Immutable<std::vector<Immutable<style::Layer::Impl>>> layers;

    // The style's global state, used by "global-state" expressions.
    const std::shared_ptr<const GlobalStateMap> globalState;

    mapbox::base::WeakPtr<AnnotationManager> annotationManager;
    std::shared_ptr<FileSource> fileSource;

    const uint8_t prefetchZoomDelta;

    // For still image requests, render requested
    const bool stillImageRequest;

    const bool crossSourceCollisions;

    const bool fastPFOREnabled = false;

    const bool captureRenderedFeatures = false;

    double tileLodMinRadius = 3;
    double tileLodScale = 1;
    double tileLodPitchThreshold = (60.0 / 180.0) * std::numbers::pi;
    double tileLodZoomShift = 0;
    TileLodMode tileLodMode = TileLodMode::Default;
    TerrainLoadMode terrainLoadMode = TerrainLoadMode::Quality;
    TerrainSkirtLength terrainSkirtLength = TerrainSkirtLength::Auto;
    // Distance haze over the terrain (Map::setTerrainHaze); a range of 0 is no haze.
    Color terrainHazeColor;
    float terrainHazeRange = 0.0f;
    // Debug: when set, RenderTerrain logs the camera eye's clearance over the terrain
    // (ABOVE-GROUND ...). Off by default; the per-frame elevation sampling is skipped entirely
    // when off, so it has no cost unless explicitly enabled (Map::setDebugAboveGroundLog).
    bool debugAboveGroundLog = false;
    RenderQuality renderQuality = RenderQuality::High;
    // Minimum interval between consecutive symbol placements (Map::setPlacementInterval), or nullopt.
    std::optional<Duration> placementInterval;
    // The center a running camera animation is headed for (Transform::getTransitionTargetCenter):
    // the renderer reports the ground there so the map can ease the center's height to it.
    std::optional<LatLng> transitionTargetCenter;
    // Symbols left out at placement (Map::setSymbolClip), or null. A new pointer forces a placement.
    std::shared_ptr<const SymbolClip> symbolClip;
    // Symbol layers that collide only among themselves (Map::setIsolatedCollisionLayers). A new pointer forces a
    // placement.
    std::shared_ptr<const std::set<std::string>> isolatedCollisionLayers;
    // The shading of the casting extrusions (Map::setShading), or null when it is off.
    std::shared_ptr<const ShadingOptions> shading;

    SubdivisionGranularitySetting subdivisionGranularity = SubdivisionGranularitySetting::none();

    // The globe sky (Map::setGlobeSky, Map::setGlobeSkyImage); unset draws none.
    std::optional<GlobeSkyOptions> globeSky;
    std::shared_ptr<const GlobeSkyImages> globeSkyImages;

    // The navigation puck as a 3D vehicle (Map::setVehiclePuck); unset draws none.
    std::optional<VehiclePuck> vehiclePuck;
};

} // namespace mln
