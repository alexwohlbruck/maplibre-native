# Parchment fork of MapLibre Native

This fork carries the engine changes Parchment's map needs on iOS and Android, so the native apps render the same map
as the web app. The web app runs on the MapLibre GL JS fork
[`alexwohlbruck/maplibre-gl-js`](https://github.com/alexwohlbruck/maplibre-gl-js); its [`FORK.md`](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md) is the specification: every feature
below is ported from the behaviour documented there, and changes made here are documented back in this file. Upstream's
own fork history (from mapbox-gl-native) is in [upstream's `FORK.md`](https://github.com/maplibre/maplibre-native/blob/main/FORK.md).

## Base

- **Branch:** `parchment/main`, the default for fork work. Feature branches come off it.
- **Upstream base:** `upstream/feature/terrain-3d`, upstream's unreleased 3D terrain branch (all four backends),
  merged at `7e429095c77`. It branched from `ios-v7.1.0` (`73bf38e49e6`), which is `android-v13.8.0` (`d2a1ce968cb`)
  plus the iOS release commit; both platforms build from the same core. Every terrain-dependent feature below builds on
  it.
- **Terrain camera differs from GL JS by default:** upstream leaves `Map::setCenterClampedToGround` off, where GL JS
  clamps the centre to the ground. Off, the camera orbits a sea-level point under the terrain, so it sits closer and
  higher ground fills more of the frame. To match the web, the apps turn it on (`MLNMapView.centerClampedToGround`,
  `MapLibreMap.setCenterClampedToGround(true)`); headless renders set the centre altitude to the ground instead
  (`mbgl-render -A <metres>`).
- **Syncing:** merge, never rebase: published tags point into this history.
  - Until terrain ships in a release, merge `upstream/feature/terrain-3d` into `parchment/main` as it moves
    (`git fetch upstream feature/terrain-3d && git merge upstream/feature/terrain-3d`). Check how far behind we are with
    `git rev-list --count parchment/main..upstream/feature/terrain-3d`.
  - Once upstream releases terrain, merge its release tags instead (`ios-v…`/`android-v…`), which also carry the branch.
  - Prefer upstream's fix where both sides changed the same code. After each merge, regenerate the style code (see
    below; the diff should be empty), run `StyleParser.ParchmentForkProperties`, `StyleConversion.Terrain*` and the
    terrain render tests on the macOS Metal runner (`mbgl-render-test-runner --manifestPath
    metrics/ios-metal-render-test-runner-style.json -f render-tests/terrain/`), and update the table below wherever a
    feature had to be reworked.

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

The web fork's style properties (its `src/style-spec/fork_extensions.ts`) live in `scripts/style-spec-parchment.mjs`, with
the same names, types, defaults, expression parameters and property types. `scripts/style-spec.mjs` applies them to
the reference spec after upstream's own tweaks, so all three generators see them: core (`scripts/generate-style-code.mjs`),
Android (`platform/android/scripts/generate-style-code.mjs`) and darwin (`platform/darwin/scripts/generate-style-code.mjs`).
`symbol-height-offset` is added there too: it is upstream GL JS's, and Native's reference spec does not have it yet.

To regenerate after editing the spec, with `npm ci` done once:

```sh
node scripts/generate-style-code.mjs
node platform/android/scripts/generate-style-code.mjs
git diff --name-only | grep -E '\.(hpp|cpp|h|mm)$' | xargs clang-format -i   # clang-format 20.1.8, as pre-commit
```

Core and Android output is committed; darwin's is generated by Bazel during the iOS build and is not. Hand-written
support for a new property:

- **Enums** with values of their own (`SymbolHeightAnchorType`, `SymbolAnchorOffsetAlignmentType`,
  `FillExtrusionGroundType`) are declared in `include/mln/style/types.hpp`, named in `src/mln/style/types.cpp`, and
  instantiated in `conversion/{constant,function,property_value}.cpp` and `expression/value.cpp`.
  `line-pitch-alignment` reuses `AlignmentType`.
- **Data-driven paint properties** need an attribute and uniform name (`roof_color`, `facade_style`, `facade_seed` in
  `src/mln/shaders/{attributes,uniforms}.hpp`). No drawable binds them until the shading is ported.
- `test/style/style_parser.test.cpp` (`StyleParser.ParchmentForkProperties`) loads a style using every property, with
  the root `projection`, `sky` and `terrain` keys, and checks that nothing is logged or dropped.

`terrain.shading` is read by hand: the root `terrain` object has no generated code, so `style::Terrain` carries it
(`getShading`/`setShading`, default 0) and `conversion/terrain.cpp` parses it; `StyleConversion.TerrainShading` covers
it. The root `projection` and `sky` keys are skipped without a warning, so they never drop a layer.

Layer metadata keys (`parchment:decal`, `parchment:horizon-fade`, `parchment:tile-fade`) are read from the layer's
`metadata`, not the spec.

## Plan view: field of view and clip distances

Parchment's flat top-down view narrows the vertical field of view to 0.5° and closes the clip planes around the map
(the web's `plan-view.ts`: `nearZ = 0.5 × d`, `farZ = 2 × d`, `d` the camera-to-centre distance at that field of
view), and restores both at any pitch.

- **Field of view** is upstream's `CameraOptions::fov` in degrees (`jumpTo`/`easeTo` ease it with the camera; read back
  from `Map::getCameraOptions().fov`), held in radians by `TransformState::setFieldOfView`/`getFieldOfView`, clamped to
  0.1–150°. The camera distance follows it as in GL JS: `getCameraToCenterDistance() = 0.5 × height / tan(fov / 2)`,
  keeping centre and zoom. The fork adds `Map::setFieldOfView(double degrees)` (via `Transform::setFieldOfView(radians)`,
  clamped; NaN ignored with a warning), which writes the state and requests a render like `setNearFarZ`: no camera
  events, and a running transition keeps its frame function, `transitionStart` and `transitionDuration`. Going through
  `jumpTo` instead would finish that transition and restart the clock under it, snapping a 0 → 30° pitch ease (the app
  switches the field of view as the pitch leaves 0) to its end. A running `easeTo`/`flyTo` only writes the field of view
  when its own target differs, so the new value holds. iOS `MLNMapView.fieldOfView` and Android
  `MapLibreMap.setFieldOfView(double)`/`getFieldOfView()` call it; Android refreshes its cached `CameraPosition`
  (`onCameraMove`) but no longer cancels transitions or notifies developer-animation listeners.
- **Clip distances** (`Map::setNearFarZ(std::optional<NearFarZ>)`, `getNearFarZ()`; `NearFarZ` in
  `include/mln/map/camera.hpp`), in the units of the camera-to-centre distance (logical pixels at the map's centre).
  `TransformState` keeps the override and `getProjMatrix` uses it in place of both the `nearZ` argument and the computed
  far plane, so it replaces the near plane of every projection matrix (`projMatrix`, `alignedProjMatrix` and the
  fill-extrusion `nearClippedProjMatrix`) and the matrices used for queries and unprojection. Kept through camera changes;
  empty hands the planes back. Ignored with a warning unless `0 < nearZ < farZ`, both finite; the same value again is a
  no-op. Metal (and Vulkan, WebGPU) clip z at 0 where most layers still project to GL's [-1, 1], which would put the
  near plane at `2nf / (n + f)` (0.8 × d for the plan planes); `TransformParameters` moves the renderer's near plane to
  `nf / (2f - n)` there so the clip lands on `nearZ`; layers remapped to [0, 1] (terrain, draped, extrusions on terrain)
  clip a little nearer. iOS `MLNMapView.nearFarZ` (`MLNNearFarZ`, `{0, 0}` = computed); Android `MapLibreMap.setNearFarZ(NearFarZ)` /
  `getNearFarZ()` (`null` = computed). No globe yet, so nothing to exempt.
- `getProjMatrix` takes its near plane as a `double`: the old `uint16_t` wrapped `0.1 × d` once the camera retreats past
  65,535 px (a 0.5° field of view on a view over ~5,700 px tall, or 0.1° over ~1,150 px).
- A far plane short of the map plane drops every tile, as in GL JS: the tile cover's frustum test uses flat tiles.
- **Narrow field of view:** tile cover and symbol placement need nothing (flat on, every tile and label is at the same
  distance; `TileZoomFunction` takes the field of view, as GL JS's does). The terrain symbol-occlusion ramp
  (`calculate_visibility`) is scaled for a one-pixel near plane; the plan planes spread depth far wider, so it would fade
  labels behind terrain much sooner. Nothing hides behind terrain looking straight down, but clear the planes at any pitch. `MLNMapCamera.altitude` and
  `viewingDistance` still describe the camera at the default field of view.
- Tests: `Transform.FieldOfViewMovesTheCamera`, `Transform.FieldOfViewLeavesARunningEaseAlone`, `Transform.NearFarZ`, `Map.FieldOfView`, `Map.NearFarZ`, `TileCover.PlanViewCoversTheSameTiles`; iOS `MLNMapViewFieldOfViewTests` (incl. `testFieldOfViewLeavesARunningAnimationAlone`),
  Android `FieldOfViewTest`; render tests `fill-extrusion-plan-view/`: `narrow-fov` (roofs only, on their footprints), `default-field-of-view`
  (its control: walls, leaning roofs) and `near-plane-clips` (roofs and upper walls cut at `nearZ`). The render tests
  take `["setVerticalFieldOfView", deg]` and `["setNearFarZ", {"nearZ", "farZ"} | null]`. The web fork has no render test
  for `setNearFarZ` to port.

## Features

Status: not started, parsed, not rendered (the style properties load and are stored, nothing draws them), in progress,
done (iOS/Android). Order follows the web doc's
[porting order](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#porting-order).

| Area | Feature | Status |
|---|---|---|
| Terrain and draping | 3D terrain (upstream `feature/terrain-3d`: raster-dem `terrain`, draping, terrain-aware camera and queries) | done (merged from upstream; iOS/Android) |
| Transit lines | [Variable `line-offset` along `line-progress`](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#variable-line-offset-along-line-progress) | not started |
| Transit lines | [Eased `line-offset` on vector tiles, and lines clipped rather than clamped](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#eased-line-offset-on-vector-tiles-and-lines-clipped-rather-than-clamped) | not started |
| Transit lines | [`line-rounded-corner-distance`](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#line-rounded-corner-distance) | parsed, not rendered |
| Transit lines | [`symbol-anchor-offset` and `symbol-anchor-offset-alignment`](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#symbol-anchor-offset-and-symbol-anchor-offset-alignment) | parsed, not rendered |
| Transit lines | [Isolated collision layers](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#isolated-collision-layers) | not started |
| Line elevation | [Elevation profiles (`line-elevation-profile`)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#elevation-profiles-line-elevation-profile) | parsed, not rendered |
| Line elevation | [Datum heights and `line-pitch-alignment`](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#datum-heights-and-line-pitch-alignment) | parsed, not rendered |
| Line elevation | [Draw order: underground in place, overground after the last 3D layer](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#draw-order-underground-in-place-overground-after-the-last-3d-layer) | not started |
| Line elevation | [Profile point snapping and run paths](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#profile-point-snapping-and-run-paths) | not started |
| Line elevation | [symbol-height-anchor per feature](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#symbol-height-anchor-per-feature) | parsed, not rendered (with `symbol-height-offset`) |
| Line elevation | [Symbol elevation profiles (`symbol-elevation-profile`)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#symbol-elevation-profiles-symbol-elevation-profile) | parsed, not rendered |
| Symbols and fading | [Distant label gamma precision](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#distant-label-gamma-precision) | not started |
| Symbols and fading | [Decal icons (`parchment:decal`)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#decal-icons-parchmentdecal) | not started |
| Symbols and fading | [Horizon fade for lines, symbols and circles (`parchment:horizon-fade`)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#horizon-fade-for-lines-symbols-and-circles-parchmenthorizon-fade) | not started |
| Symbols and fading | [Tile fade-in (`parchment:tile-fade`)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#tile-fade-in-parchmenttile-fade) | not started |
| Symbols and fading | [Terrain haze over the horizon-fade band](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#terrain-haze-over-the-horizon-fade-band) | not started |
| Terrain and draping | [Drape beneath (`drapeBeneath` map option)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#drape-beneath-drapebeneath-map-option) | not started |
| Terrain and draping | [Terrain worker (DEM decodes on a dedicated worker)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#terrain-worker-dem-decodes-on-a-dedicated-worker) | not started |
| Terrain and draping | [Per-frame elevation-range cache](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#per-frame-elevation-range-cache) | not started |
| Terrain and draping | [Building ground elevation from a CPU-computed buffer, at a tile-agreed anchor](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#building-ground-elevation-from-a-cpu-computed-buffer-at-a-tile-agreed-anchor) | not started |
| Terrain and draping | [`fill-extrusion-ground`: standing at the anchor instead of the footprint](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#fill-extrusion-ground-standing-at-the-anchor-instead-of-the-footprint) | parsed, not rendered |
| Terrain and draping | [Anchors kept on the GPU for custom layers](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#anchors-kept-on-the-gpu-for-custom-layers) | not started |
| Terrain and draping | [Whole depth range under terrain](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#whole-depth-range-under-terrain) | not started |
| Terrain and draping | [3D depth range for custom layers](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#3d-depth-range-for-custom-layers) | not started |
| Terrain and draping | [Clip distances (`setNearFarZ`)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#clip-distances-setnearfarz) | done (iOS/Android; see [Plan view](#plan-view-field-of-view-and-clip-distances)) |
| Terrain and draping | Field of view (GL JS `setVerticalFieldOfView`) | done (upstream's; iOS/Android; see [Plan view](#plan-view-field-of-view-and-clip-distances)) |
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
| Shading | [Sun shadows and ground occlusion](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#sun-shadows-and-ground-occlusion) | parsed, not rendered (`fill-extrusion-cast-shadows`, `-roof-color`, `-facade-style`, `-facade-seed`) |
| Shading | [Ground occlusion handed to casters; shading textures on their own unit](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#ground-occlusion-handed-to-casters-shading-textures-on-their-own-unit) | not started |
| Shading | [Lamplight (light map from overhead, building spill)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#lamplight-light-map-from-overhead-building-spill) | not started |
| Shading | [Terrain relief shading](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#terrain-relief-shading) | parsed, not rendered (`terrain.shading` on `style::Terrain`) |
