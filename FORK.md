# Parchment fork of MapLibre Native

This fork carries the engine changes Parchment's map needs on iOS and Android, so the native apps render the same map
as the web app. The web app runs on the MapLibre GL JS fork
[`alexwohlbruck/maplibre-gl-js`](https://github.com/alexwohlbruck/maplibre-gl-js); its [`FORK.md`](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md) is the specification: every feature
below is ported from the behaviour documented there, and changes made here are documented back in this file. Upstream's
own fork history (from mapbox-gl-native) is in [upstream's `FORK.md`](https://github.com/maplibre/maplibre-native/blob/main/FORK.md).

## Base

- **Branch:** `parchment/main`, the default for fork work. Feature branches come off it.
- **Upstream base:** `ios-v7.1.0` (`73bf38e49e6`), which is `android-v13.8.0` (`d2a1ce968cb`) plus the iOS release
  commit; both platforms build from the same core.
- **Syncing:** merge upstream's next release tags into `parchment/main` (never rebase: published tags point into this
  history), preferring upstream's fix where both sides changed the same code, then update the table below wherever a
  feature had to be reworked.
- **Terrain:** upstream's 3D terrain is on `upstream/feature/terrain-3d` (all four backends) and not yet released.
  Every terrain-dependent feature below builds on it, so merge that branch (or the release that ships it) first.

## Versioning

Tags mirror the web fork's `v<upstream>-transit.N-terrain.M`, with upstream's platform prefixes, both cut from the same
commit: `ios-v7.1.0-transit.1-terrain.1` and `android-v13.8.0-transit.1-terrain.1`. Bump the last number for each fork
release; after an upstream sync, restart at `-transit.1-terrain.1` on the new upstream versions.

## Distribution

- **iOS:** a GitHub release on this repo carries `MapLibre.xcframework.zip`. The app consumes it as an SPM
  `.binaryTarget(url:checksum:)`; in development it points at the local
  `dist-parchment/ios/MapLibre.xcframework` with `.binaryTarget(path:)` instead.
- **Android:** a Maven repository (`org.maplibre.gl:android-sdk-opengl:<version>`), published to GitHub Packages on
  release; in development the app lists `dist-parchment/android/maven` as its first repository. The POM brings the
  SDK's transitive dependencies, which a bare AAR would not.
- **Renderers:** Metal on iOS, OpenGL ES on Android. Every shader change is written twice (GLSL in `shaders/`, MSL in
  `include/mln/shaders/mtl/`); Vulkan (`include/mln/shaders/vulkan/`) is not maintained until Android switches to it.

## Building

Scripts in `scripts/parchment/` write to `dist-parchment/` (git-ignored). Both are incremental: Bazel and Gradle/CMake
keep their caches between runs, so a rebuild recompiles only what changed.

```sh
scripts/parchment/build-ios.sh             # arm64 device + arm64 simulator, Metal, optimized
scripts/parchment/build-ios.sh --release   # all slices, thin LTO, stripped, dSYMs
scripts/parchment/build-android.sh             # OpenGL ES, Release, arm64-v8a, no LTO, local Maven repo
scripts/parchment/build-android.sh --release   # all ABIs, LTO
```

Requirements: Xcode and `bazelisk` (`brew install bazelisk`) for iOS; for Android, the SDK (Gradle fetches NDK
`28.2.13676358` itself), Android Studio's JDK, and `brew install ninja ccache` (the SDK has no CMake, so the PATH one is
used). Fork-only build changes: the `MapLibre.dynamic.arm64` target in `platform/ios/BUILD.bazel`; on Android,
`-Pmaplibre.versionName` (artifact settings) and `-Pmaplibre.lto=false` (`MLN_ANDROID_LTO` in `android.cmake`), since
full LTO relinks the whole library on every change.

## Spec additions

Fork style properties are added to the reference spec in code, as `scripts/style-spec.mjs` already does for
upstream's own additions, then `node scripts/generate-style-code.mjs` regenerates the property classes. Layer metadata
keys (`parchment:decal`, `parchment:horizon-fade`, `parchment:tile-fade`) are read from the layer's `metadata`.

## Features

Status: not started, in progress, done (iOS/Android). Order follows the web doc's
[porting order](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#porting-order).

| Area | Feature | Status |
|---|---|---|
| Transit lines | [Variable `line-offset` along `line-progress`](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#variable-line-offset-along-line-progress) | not started |
| Transit lines | [Eased `line-offset` on vector tiles, and lines clipped rather than clamped](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#eased-line-offset-on-vector-tiles-and-lines-clipped-rather-than-clamped) | not started |
| Transit lines | [`line-rounded-corner-distance`](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#line-rounded-corner-distance) | not started |
| Transit lines | [`symbol-anchor-offset` and `symbol-anchor-offset-alignment`](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#symbol-anchor-offset-and-symbol-anchor-offset-alignment) | not started |
| Transit lines | [Isolated collision layers](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#isolated-collision-layers) | not started |
| Line elevation | [Elevation profiles (`line-elevation-profile`)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#elevation-profiles-line-elevation-profile) | not started |
| Line elevation | [Datum heights and `line-pitch-alignment`](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#datum-heights-and-line-pitch-alignment) | not started |
| Line elevation | [Draw order: underground in place, overground after the last 3D layer](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#draw-order-underground-in-place-overground-after-the-last-3d-layer) | not started |
| Line elevation | [Profile point snapping and run paths](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#profile-point-snapping-and-run-paths) | not started |
| Line elevation | [symbol-height-anchor per feature](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#symbol-height-anchor-per-feature) | not started |
| Line elevation | [Symbol elevation profiles (`symbol-elevation-profile`)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#symbol-elevation-profiles-symbol-elevation-profile) | not started |
| Symbols and fading | [Distant label gamma precision](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#distant-label-gamma-precision) | not started |
| Symbols and fading | [Decal icons (`parchment:decal`)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#decal-icons-parchmentdecal) | not started |
| Symbols and fading | [Horizon fade for lines, symbols and circles (`parchment:horizon-fade`)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#horizon-fade-for-lines-symbols-and-circles-parchmenthorizon-fade) | not started |
| Symbols and fading | [Tile fade-in (`parchment:tile-fade`)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#tile-fade-in-parchmenttile-fade) | not started |
| Symbols and fading | [Terrain haze over the horizon-fade band](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#terrain-haze-over-the-horizon-fade-band) | not started |
| Terrain and draping | [Drape beneath (`drapeBeneath` map option)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#drape-beneath-drapebeneath-map-option) | not started |
| Terrain and draping | [Terrain worker (DEM decodes on a dedicated worker)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#terrain-worker-dem-decodes-on-a-dedicated-worker) | not started |
| Terrain and draping | [Per-frame elevation-range cache](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#per-frame-elevation-range-cache) | not started |
| Terrain and draping | [Building ground elevation from a CPU-computed buffer, at a tile-agreed anchor](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#building-ground-elevation-from-a-cpu-computed-buffer-at-a-tile-agreed-anchor) | not started |
| Terrain and draping | [`fill-extrusion-ground`: standing at the anchor instead of the footprint](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#fill-extrusion-ground-standing-at-the-anchor-instead-of-the-footprint) | not started |
| Terrain and draping | [Anchors kept on the GPU for custom layers](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#anchors-kept-on-the-gpu-for-custom-layers) | not started |
| Terrain and draping | [Whole depth range under terrain](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#whole-depth-range-under-terrain) | not started |
| Terrain and draping | [3D depth range for custom layers](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#3d-depth-range-for-custom-layers) | not started |
| Terrain and draping | [Clip distances (`setNearFarZ`)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#clip-distances-setnearfarz) | not started |
| Performance | [Clipping-mask reuse across sources, redrawing only missing masks](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#clipping-mask-reuse-across-sources-redrawing-only-missing-masks) | not started |
| Performance | [Tile cache kept through a layer change](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#tile-cache-kept-through-a-layer-change) | not started |
| Performance | [Parse a tile's layers as they are read (main thread)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#parse-a-tiles-layers-as-they-are-read-main-thread) | not started |
| Performance | [Labels placed less often while the camera moves](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#labels-placed-less-often-while-the-camera-moves) | not started |
| Performance | [Placement interval floor (`setPlacementInterval`)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#placement-interval-floor-setplacementinterval) | not started |
| Performance | [Covering tiles shared between sources](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#covering-tiles-shared-between-sources) | not started |
| Performance | [Symbol layers indexed by source](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#symbol-layers-indexed-by-source) | not started |
| Performance | [Source features read a range at a time](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#source-features-read-a-range-at-a-time) | not started |
| Performance | [Layer programs link without blocking](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#layer-programs-link-without-blocking) | not started |
| Hiding without reload | [Muted layers](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#muted-layers) | not started |
| Hiding without reload | [Symbol clip at placement](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#symbol-clip-at-placement) | not started |
| Hiding without reload | [Extrusions dropped by a negative height](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#extrusions-dropped-by-a-negative-height) | not started |
| Shading | [Sun shadows and ground occlusion](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#sun-shadows-and-ground-occlusion) | not started |
| Shading | [Ground occlusion handed to casters; shading textures on their own unit](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#ground-occlusion-handed-to-casters-shading-textures-on-their-own-unit) | not started |
| Shading | [Lamplight (light map from overhead, building spill)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#lamplight-light-map-from-overhead-building-spill) | not started |
| Shading | [Terrain relief shading](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#terrain-relief-shading) | not started |
