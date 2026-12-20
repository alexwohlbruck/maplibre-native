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
- **Globe:** upstream's globe release `release/2026.11.2-globe` (`a8e58afd675`, tagged `ios-v2026.11.2-globe` and
  `android-v2026.11.2-globe`), merged on top of the terrain base. `upstream/feature/globe` is its older line (phase 12bz,
  October) and is superseded by the release branches; merge newer `*-globe` release tags as they appear. Built with
  `MLN_WITH_GLOBE` (on by default; Bazel `--//:globe`). See [Globe](#globe).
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

- **iOS:** the app links the prebuilt `dist-parchment/ios/MapLibre.xcframework` directly: Parchment's `ios/project.yml`
  names it by relative path (`../../maplibre-native/dist-parchment/ios/MapLibre.xcframework`, embedded), so this repo
  is checked out beside the app's. There is no Swift package or binary target, and no release asset is published yet.
- **Android:** a local Maven repository (`org.maplibre.gl:android-sdk-opengl:<version>`), nothing published yet.
  Parchment's `android/settings.gradle.kts` lists `~/Documents/code/maplibre-native/dist-parchment/android/maven` as
  its first repository (override with `-Pparchment.maplibreMaven=<dir>`). The POM brings the
  SDK's transitive dependencies, which a bare AAR would not. The AAR's consumer rules (`proguard-rules.pro`) keep
  every native method in `org.maplibre.android` and the Java members native code calls by name, so an app's R8
  release build does not strip a fork entry point the app never calls (`terrain.32`; before, `RegisterNatives` threw
  `NoSuchMethodError` for `nativeDeckSurfaceAt`).
- **Renderers:** Metal on iOS, OpenGL ES on Android. Every shader change is written twice (GLSL in `shaders/`, MSL in
  `include/mln/shaders/mtl/`); Vulkan (`include/mln/shaders/vulkan/`) is not maintained until Android switches to it.

## Building

Scripts in `scripts/parchment/` write to `dist-parchment/` (git-ignored). Both are incremental: Bazel and Gradle/CMake
keep their caches between runs, so a rebuild recompiles only what changed.

```sh
scripts/parchment/build-ios.sh             # arm64 device + arm64 simulator, Metal, optimized
scripts/parchment/build-ios.sh --release   # all slices, thin LTO, stripped, dSYMs
scripts/parchment/build-ios.sh --maccatalyst   # adds the arm64 Mac Catalyst slice (with or without --release)
scripts/parchment/build-android.sh             # OpenGL ES, Release, arm64-v8a, no LTO, local Maven repo
scripts/parchment/build-android.sh --release   # all ABIs, no LTO (terrain.57)
```

Requirements: Xcode and `bazelisk` (`brew install bazelisk`) for iOS; for Android, the SDK (Gradle fetches NDK
`28.2.13676358` itself), Android Studio's JDK, and `brew install ninja ccache` (the SDK has no CMake, so the PATH one is
used). Fork-only build changes: the `MapLibre.dynamic.arm64` target in `platform/ios/BUILD.bazel`; on Android,
`-Pmaplibre.versionName` (artifact settings) and `-Pmaplibre.lto=false` (`MLN_ANDROID_LTO` in `android.cmake`), since
full LTO relinks the whole library on every change.

### Mac Catalyst

Parchment's Mac app is a Mac Catalyst build of the iOS app, so the xcframework carries a third slice,
`ios-arm64-maccatalyst`, beside `ios-arm64` and `ios-arm64-simulator`. Same sources, same Metal renderer, same shaders
(compiled at runtime from source, as on iOS). `build-ios.sh --maccatalyst` builds it.

rules_apple has no Catalyst platform, so the slice is built as the macOS slice of a new target,
`MapLibre.dynamic.maccatalyst` (`platform/ios/BUILD.bazel`), and retargeted:

- `--//platform/macos:macos_loop=maccatalyst`, a new value of the existing flag. Under it `platform/default` takes the
  iOS sources and `darwin-loop` (CFRunLoop, NSURLSession, the Darwin collator), not libuv, curl and ICU dylibs.
- `--copt=--target=arm64-apple-ios15.5-macabi` and the iOSSupport header and framework paths
  (`-iframework <sdk>/System/iOSSupport/System/Library/Frameworks`, `-isystem <sdk>/System/iOSSupport/usr/include`),
  which Xcode passes for Catalyst and clang doesn't add on its own.
- `--features=-default_required_flags`: apple_support's link step appends its own `-target arm64-apple-macosx`
  after every `--linkopt`, and ld refuses Catalyst objects in a macOS link. With the feature off, the
  same `--target` goes in through `--linkopt`. The feature only carries `-target`, `-no-canonical-prefixes` and
  environment that the ObjC actions get from Bazel anyway.
- `scripts/parchment/catalyst-framework.sh` then fixes the bundle: it points MetalKit and WebKit at their
  `/System/iOSSupport` install names (the link resolves the macOS stubs first, and a Catalyst process can't load
  those), moves the shallow iOS layout into `Versions/A` with the macOS symlinks, and recompiles `Images.xcassets`
  for UIKit on the Mac (`actool --platform macosx --target-device mac --ui-framework-family uikit`).
- `xcodebuild -create-xcframework` joins it to the iOS slices; the device and simulator binaries are untouched.

One source change: `MLNFoundation.h` forward-declares `EAGLContext` under `TARGET_OS_MACCATALYST`. Catalyst has no
OpenGL ES, and the iOS headers name the type in properties that return nil under Metal.

**Porting:** nothing to port; this is a build of the existing iOS SDK. MapLibre Native's own CI doesn't build Catalyst,
so an upstream sync can break it without notice: rebuild with `--maccatalyst` after each merge.

### Render-test fixtures

Parchment's fixtures (tiles, model packs and landmark models, the globe-sky images, the GeoJSON of the terrain tests)
live as plain files under `metrics/integration/` (`tiles/`, `models/`, `image/`, `geojson/`), not in
`metrics/cache-style.db`. The runner's `ProxyFileSource` reads a `local://` or `mapbox://render-tests/` resource the
cache database lacks from the manifest's test root (query string dropped), so a new fixture is a file added there, and
the scripts in `scripts/parchment/` write only files. `cache-style.db` is upstream's (`feature/terrain-3d`'s, a blob
already in history), so do not commit changes to it: each one adds a whole new ~50 MB copy to the history, which is
why GitHub warned at 56.7 MB. An upstream merge that changes it takes upstream's side. Git LFS is not used, since
upstream tracks the file directly and every upstream merge would conflict. The Android render-test app zips those
directories too (`render-test/android/app/src/main/assets/to_zip.txt`).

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
  the root `projection`, `sky` and `terrain` keys, and checks that nothing is logged or dropped. `projection` is parsed
  by upstream's globe code (see [Globe](#globe)); `sky` is still skipped.

`terrain.shading` is read by hand: the root `terrain` object has no generated code, so `style::Terrain` carries it
(`getShading`/`setShading`, default 0) and `conversion/terrain.cpp` parses it; `StyleConversion.TerrainShading` covers
it. The apps set it with the terrain: iOS `MLNTerrain.shading` (`-initWithSourceIdentifier:exaggeration:shading:`, the
designated initializer; the other two give 0), Android `Terrain(source, exaggeration, shading)` (`shading` defaults to
0; JNI `nativeSetTerrain(source, exaggeration, shading)`, `nativeGetTerrainShading`). Both read it back from the style,
and it is part of equality. Tests: `MLNTerrainTests` (`testShadingReadsBack`,
`testTerrainsDifferingOnlyInShadingAreNotEqual`), Android `TerrainTest`. The root `sky` key is skipped without a warning, so it never drops a layer.

Layer metadata keys (`parchment:decal`, `parchment:horizon-fade`, `parchment:tile-fade`) are read from the layer's
`metadata`, not the spec: see [Symbols and fading](#symbols-and-fading).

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
  `getNearFarZ()` (`null` = computed). The globe's vertical-perspective matrices keep their own planes, as GL JS's do;
  the Mercator fallback it blends towards takes the override, so the apps clear it while the globe draws, as the web's
  plan view (top-down only off the globe) does.
- `getProjMatrix` takes its near plane as a `double`: the old `uint16_t` wrapped `0.1 × d` once the camera retreats past
  65,535 px (a 0.5° field of view on a view over ~5,700 px tall, or 0.1° over ~1,150 px).
- A far plane short of the map plane drops every tile, as in GL JS: the tile cover's frustum test uses flat tiles.
- **Narrow field of view:** tile cover and symbol placement need nothing (flat on, every tile and label is at the same
  distance; `TileZoomFunction` takes the field of view, as GL JS's does). The terrain symbol-occlusion ramp
  (`calculate_visibility`) is scaled for a one-pixel near plane; the plan planes spread depth far wider, so it would fade
  labels behind terrain much sooner. Nothing hides behind terrain looking straight down, but clear the planes at any pitch. `MLNMapCamera.altitude` and
  `viewingDistance` still describe the camera at the default field of view.
- **Labels along lines** are pitched with the map, so their clip w is the camera distance: 73,338 px for a 640 px view
  at 0.5°. The Metal SDF shaders passed it to the fragment stage as `half` (max 65,504), which overflowed to infinity and
  drew each glyph as a flat grey quad. It is a `float` now, and the GLSL `v_data1` varyings and gamma locals are
  `highp`: the web fork's distant label gamma precision fix.
- Tests: `Transform.FieldOfViewMovesTheCamera`, `Transform.FieldOfViewLeavesARunningEaseAlone`, `Transform.NearFarZ`, `Map.FieldOfView`, `Map.NearFarZ`, `TileCover.PlanViewCoversTheSameTiles`; iOS `MLNMapViewFieldOfViewTests` (incl. `testFieldOfViewLeavesARunningAnimationAlone`),
  Android `FieldOfViewTest`; render tests `fill-extrusion-plan-view/`: `narrow-fov` (roofs only, on their footprints), `default-field-of-view`
  (its control: walls, leaning roofs) and `near-plane-clips` (roofs and upper walls cut at `nearZ`);
  `plan-view/line-labels-narrow-fov` (line labels at 0.5° with the plan planes; its image is the web fork's, rendered in
  Chromium). The render tests
  take `["setVerticalFieldOfView", deg]` and `["setNearFarZ", {"nearZ", "farZ"} | null]`. The web fork has no render test
  for `setNearFarZ` to port.

## Runtime style JSON

Adding a layer or source from style-spec JSON on a loaded map, so the apps add overlays without reloading the style.
Not a web fork feature: GL JS's `map.addLayer(json, beforeId)` and `map.addSource(id, json)` already take JSON, and
this gives the native apps the same entry point, handing the engine the JSON the web hands MapLibre GL.

**APIs.** Errors come back as values; none of these throw or raise for bad JSON.

| | Core (`mln::style::Style`) | iOS (`MLNStyle`) | Android (`Style`) |
|---|---|---|---|
| Add a layer | `addLayerFromJSON(json, std::optional<std::string> beforeLayerID)` → `expected<Layer*, std::string>` | `-addLayerWithJSON:belowLayerWithIdentifier:error:` → `MLNStyleLayer *` or `nil` (Swift `addLayer(json:below:) throws`) | `addLayerFromJson(String json, @Nullable String below)` → `Style.JsonResult<Layer>` |
| Add a source | `addSourceFromJSON(id, json)` → `expected<Source*, std::string>` | `-addSourceWithIdentifier:JSON:error:` → `MLNSource *` or `nil` (Swift `addSource(identifier:json:) throws`) | `addSourceFromJson(String id, String json)` → `Style.JsonResult<Source>` |
| Change a layer | `setLayerPropertiesFromJSON(layerID, json)` → `std::optional<std::string>` (the error) | `-setLayerPropertiesWithJSON:forLayerWithIdentifier:error:` → `BOOL` | `setLayerPropertiesFromJson(String layerId, String json)` → `@Nullable String` (the error) |

iOS errors are `MLNErrorDomain`, `MLNErrorCodeInvalidStyleJSON` (12), with the core message as the localized
description; they are logged too. Android's `JsonResult` has `getValue()`, `getError()` and `isSuccess()`; the JNI
methods (`nativeAddLayerFromJson`, `nativeAddSourceFromJson`) throw `CannotAddLayerException` /
`CannotAddSourceException`, which `Style` catches. The returned wrappers are the style's own peers: the same object
`layerWithIdentifier:` / `getLayer` returns afterwards, typed (`MLNLineStyleLayer`, `MLNShapeSource`, `LineLayer`,
`GeoJsonSource`, …), so the typed property setters and `MLNShapeSource.shape` / `GeoJsonSource.setGeoJson` work on
them.

**Behaviour.**
- **Parsed exactly as a style file.** The layer goes through `conversion::convert<std::unique_ptr<Layer>>` and the
  source through `conversion::convert<std::unique_ptr<Source>>(value, error, id)`, the converters `style::Parser` calls
  for each entry of `layers` and `sources`. Every fork property (`line-elevation-profile`, `line-pitch-alignment`,
  `line-depth-occlusion-factor`, `line-rounded-corner-distance`, line-progress `line-offset`, `symbol-anchor-offset`
  and its alignment, `symbol-height-offset`/`-anchor`, `symbol-elevation-profile`, `fill-extrusion-ground` and the
  shading paint properties) and every `metadata` key (`parchment:decal`, `parchment:horizon-fade`,
  `parchment:tile-fade`) and source key (`parchment:fine-maxzoom`) therefore behave as they do in a style file.
  Vector, raster, raster-dem, geojson and image sources are supported (everything the converter knows; not
  `ref` layers, which only make sense inside a style).
- **All or nothing.** Everything is checked before the style changes: JSON syntax, an object, the conversion, a layer
  or source id the style already has, a `beforeLayerID` that does not exist (an error, as in GL JS, where
  `Style::addLayer` would put the layer on top), and a source of the wrong kind for the layer (`supportsLayerType`). A
  source the layer names that does not exist yet is allowed, as in a style file.
- **Inline sources.** A layer whose `source` is an object adds that source too, under the layer's id (GL JS's
  `addLayer` does the same), and both are checked first.
- **Errors name the property.** The converters' messages name the value ("value must be a string"), so on a failure the
  layer's properties are set one by one on a bare layer of the same type to find the culprit:
  `layer 'route': line-color: value must be a string`. The style parser's warnings are unchanged.
- **Global state.** A visibility expression is evaluated against the current global state when the layer is added
  (`Style::Impl::addLayer`), as for a typed layer.
- **Changing a layer.** `setLayerPropertiesFromJSON` takes the members of a layer object it can change in place:
  `paint` and `layout` (each property merged in; `null` resets it to the default, `*-transition` keys allowed),
  `filter`, `minzoom`, `maxzoom` and `metadata` (`null` resets each). `id`, `type`, `source` and `source-layer` may be
  present (so a whole layer object can be passed) but must equal the layer's; changing one needs a remove and add. The
  members are first converted onto a scratch layer of the same type, so a bad value sets nothing; then they are set
  through `Layer::setProperty`, the path behind the typed setters, so the layer is updated like any runtime property
  change (a paint change does not lay its tiles out again, a layout change does). The `metadata` member replaces the
  layer's metadata keys (unset keys go back to their defaults).
- The style's `mutated` flag is set as for any other runtime change.

**What the apps must call.**
- 09 (layers): stop splicing overlays and the imagery stack into the style JSON before load. After each style load,
  add each drawn overlay's sources with `addSource(identifier:json:)` / `addSourceFromJson` and its layers with
  `addLayer(json:below:)` / `addLayerFromJson` below its slot anchor (the first layer of the next slot), from the same
  `overlays.json` entries; remove them (`removeLayer`, `removeSource`) when the drawn set changes instead of reloading.
- 17 (canvas): add `style` and `library` layers, data presets and run layers with the same calls, passing the planners'
  JSON unchanged; use `setLayerProperties(json:forLayerWithIdentifier:)` / `setLayerPropertiesFromJson` when a layer's
  paint, layout, filter or zoom range changes, and remove and add it again when its type or source changes. Keep
  setting new data on the live source (`MLNShapeSource.shape` / `GeoJsonSource.setGeoJson`).
- 15 (transit): add the Portolan sources and the ribbon and symbol layers from `portolan-layers.json` (placeholders
  filled) with these calls, and apply isolation and the time filters with `setLayerPropertiesFromJSON`.
- On a style reload, every runtime layer and source is gone, as with typed ones: re-add them from the style-loaded
  callback.
- Check the returned error in debug builds; a failure means the exported JSON does not parse in Native.

**Porting notes.** Android's JNI keeps the new methods next to `nativeSetLayerMuted` in `native_map_view.cpp`'s
registration list. Upstream has no equivalent on either SDK (Android's `Style.addLayer` takes typed layers only;
`MLNStyle` likewise), so a merge from upstream should not conflict beyond the touched lists. If upstream adds one,
prefer its signature and keep these as thin aliases until the apps move.

**Tests.** Unit: `Style.AddedFromJSONMatchesTheStyleFile` (every fork property and metadata key on raster, line,
symbol, fill-extrusion and circle layers, over vector, raster-dem with `parchment:fine-maxzoom`, raster, geojson and
image sources: added one by one on an empty style, each layer's `serialize()` and metadata equal the same style
loaded from a file, nothing logged), `Style.AddLayerFromJSONPlacesItBelowALayer`,
`Style.AddLayerFromJSONAddsAnInlineSource`, `Style.AddFromJSONReturnsErrorsAndAddsNothing` (bad JSON, missing id or
type, unknown type, duplicate ids, bad fork values naming the property, a bad filter, an incompatible source, a missing
sibling, bad sources), `Style.SetLayerPropertiesFromJSON` (merge, resets, all or nothing, fixed keys). Render:
`runtime-json/static` loads an image source under a rounded line (`line-rounded-corner-distance`,
`parchment:horizon-fade: false`), circles, and symbols with `symbol-anchor-offset-alignment: map` and
`parchment:decal`; `runtime-json/added` starts from the background and one circle layer and adds the same sources and
layers with the render-test operations `["addSourceFromJSON", id, source]` and `["addLayerFromJSON", layer,
beforeLayerID?]` (each layer below that circle layer), and must match the same `expected.png`. iOS:
`MLNStyleTests.testAddSourceAndLayerFromJSON`, `testAddFromJSONReturnsErrors`. Android: `StyleTest`
(`testAddLayerFromJsonCachesTheLayer`, `testAddFromJsonReturnsErrorsInsteadOfThrowing`, Robolectric against a mocked
native map); no instrumentation test yet, since the JNI path has only been compiled, not run on a device.

## Features

Status: not started, parsed, not rendered (the style properties load and are stored, nothing draws them), in progress,
done (iOS/Android). Done features have a section under [Ported features](#ported-features). Order follows the web doc's
[porting order](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#porting-order).

| Area | Feature | Status |
|---|---|---|
| Terrain and draping | 3D terrain (upstream `feature/terrain-3d`: raster-dem `terrain`, draping, terrain-aware camera and queries) | done (merged from upstream; iOS/Android) |
| Transit lines | [Variable `line-offset` along `line-progress`](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#variable-line-offset-along-line-progress) | done (iOS/Android; see [Line ext buffer](#line-ext-buffer-variable-offset-eased-offset-on-vector-tiles-clipped-lines-rounded-corners)) |
| Transit lines | [Eased `line-offset` on vector tiles, and lines clipped rather than clamped](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#eased-line-offset-on-vector-tiles-and-lines-clipped-rather-than-clamped) | done (iOS/Android; see [Line ext buffer](#line-ext-buffer-variable-offset-eased-offset-on-vector-tiles-clipped-lines-rounded-corners)) |
| Transit lines | [`line-rounded-corner-distance`](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#line-rounded-corner-distance) | done (iOS/Android; see [Line ext buffer](#line-ext-buffer-variable-offset-eased-offset-on-vector-tiles-clipped-lines-rounded-corners)) |
| Transit lines | [`symbol-anchor-offset` and `symbol-anchor-offset-alignment`](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#symbol-anchor-offset-and-symbol-anchor-offset-alignment) | done (iOS/Android; see [Symbol attributes](#symbol-attributes)) |
| Transit lines | [Isolated collision layers](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#isolated-collision-layers) | done (iOS/Android; see [Hiding without reload](#hiding-without-reload)) |
| Line elevation | [Elevation profiles (`line-elevation-profile`)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#elevation-profiles-line-elevation-profile) | done (iOS/Android; see [Line elevation](#line-elevation)) |
| Line elevation | [Datum heights and `line-pitch-alignment`](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#datum-heights-and-line-pitch-alignment) | done (iOS/Android; see [Line elevation](#line-elevation)) |
| Line elevation | [Draw order: underground in place, overground after the last 3D layer](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#draw-order-underground-in-place-overground-after-the-last-3d-layer) | done (iOS/Android; see [Line elevation](#line-elevation)) |
| Line elevation | [`line-occlusion-opacity`](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.21.0-transit.1-terrain.1/FORK.md#line-occlusion-opacity) | done (iOS/Android; Metal render-tested against the web; see [Line occlusion opacity](#line-occlusion-opacity)) |
| Line elevation | [Profile point snapping and run paths](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#profile-point-snapping-and-run-paths) | done (iOS/Android; see [Line elevation](#line-elevation)) |
| Line elevation | Upstream GL JS `symbol-height-offset` and `symbol-height-anchor` ([#7827](https://github.com/maplibre/maplibre-gl-js/pull/7827)) | done (iOS/Android; see [Symbol attributes](#symbol-attributes)) |
| Line elevation | [symbol-height-anchor per feature](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#symbol-height-anchor-per-feature) | done (iOS/Android; see [Symbol attributes](#symbol-attributes)) |
| Line elevation | [Symbol elevation profiles (`symbol-elevation-profile`)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#symbol-elevation-profiles-symbol-elevation-profile) | done (iOS/Android; see [Symbol attributes](#symbol-attributes)) |
| Symbols and fading | [Distant label gamma precision](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#distant-label-gamma-precision) | done (iOS/Android; see [Plan view](#plan-view-field-of-view-and-clip-distances)) |
| Symbols and fading | [Decal icons (`parchment:decal`)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#decal-icons-parchmentdecal) | done (iOS/Android; see [Symbols and fading](#symbols-and-fading)) |
| Symbols and fading | [Horizon fade for lines, symbols and circles (`parchment:horizon-fade`)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#horizon-fade-for-lines-symbols-and-circles-parchmenthorizon-fade) | done (iOS/Android; see [Symbols and fading](#symbols-and-fading)) |
| Symbols and fading | [Tile fade-in (`parchment:tile-fade`)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#tile-fade-in-parchmenttile-fade) | done without terrain (iOS/Android); with terrain on, tiles draw whole until the drape cache carries the fade (B4). See [Symbols and fading](#symbols-and-fading) |
| Symbols and fading | [Terrain haze over the horizon-fade band](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#terrain-haze-over-the-horizon-fade-band) | done (iOS/Android; see [Symbols and fading](#symbols-and-fading)) |
| Label placement | Line-label anchors measured with `text-size` at zoom 18, and layout sizes at zoom + 1, for zoom functions too (upstream GL JS's `textMaxSize`, `layoutTextSize`; a Native bug) | done (iOS/Android; see [Label placement](#label-placement)) |
| Label placement | Symbols further than 5 times the camera-to-centre distance not placed (upstream GL JS's `perspectiveRatioCutoff`) | done (iOS/Android; see [Label placement](#label-placement)) |
| Label placement | Vector sources on GL JS's per-tile cover under terrain, with DEM tiles loaded for their far, shallow tiles | done (iOS/Android; see [Label placement](#label-placement)) |
| Label placement | Tiles placed in GL JS's order (finest first, then wrap, x, y) | done (iOS/Android; see [Label placement](#label-placement)) |
| Label placement | Line labels collide along their projected, offset path (`placeCollisionCircles`), laid out along the offset line with GL JS's label-plane font size | done (iOS/Android; see [Label placement](#label-placement)) |
| Label placement | GL JS's per-tile cover past `78.5° − fov / 2` of pitch without terrain | done (iOS/Android; see [Label placement](#label-placement)) |
| Terrain and draping | Terrain carving: `TerrainCarver`, carving on parse, fine DEM zooms, `GroundSampler` (web `lib/map-terrain`; decks and tunnels P2) | done (core; the tunnels (P4) are its first owner, road beds and roofed decks follow in P5; see [Terrain carving](#terrain-carving)) |
| Terrain and draping | [Drape beneath (`drapeBeneath` map option)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#drape-beneath-drapebeneath-map-option) | done (iOS/Android; Native's only mode, the one the app sets; no terrain pass without a draped layer, `terrain.51`; render-tested on Metal against the web; see [Terrain worker, range cache and drape beneath](#terrain-worker-range-cache-and-drape-beneath-terrain51)) |
| Terrain and draping | [Terrain worker (DEM decodes on a dedicated worker)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#terrain-worker-dem-decodes-on-a-dedicated-worker) | done (iOS/Android, `terrain.51`; `Scheduler::GetTerrain`; see [Terrain worker, range cache and drape beneath](#terrain-worker-range-cache-and-drape-beneath-terrain51)) |
| Terrain and draping | [Per-frame elevation-range cache](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#per-frame-elevation-range-cache) | done (iOS/Android, `terrain.51`; `DEMElevationProvider::FrameRanges`; see [Terrain worker, range cache and drape beneath](#terrain-worker-range-cache-and-drape-beneath-terrain51)) |
| Terrain and draping | [Building ground elevation from a CPU-computed buffer, at a tile-agreed anchor](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#building-ground-elevation-from-a-cpu-computed-buffer-at-a-tile-agreed-anchor) | done (Metal render-tested; GL ES matches Metal in the ANGLE render tests, `terrain.32`; see [Building ground](#building-ground)) |
| Terrain and draping | [`fill-extrusion-ground`: standing at the anchor instead of the footprint](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#fill-extrusion-ground-standing-at-the-anchor-instead-of-the-footprint) | done (as above; see [Building ground](#building-ground)) |
| Terrain and draping | [Anchors kept on the GPU for custom layers](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#anchors-kept-on-the-gpu-for-custom-layers) | not taken: Native's custom layers never see buckets, and the objects and landmarks (core layers) read the ground from the terrain's height index, as the web's do |
| Terrain and draping | [Whole depth range under terrain](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#whole-depth-range-under-terrain) | done (iOS/Android; see [Renderer prerequisites for decks and tunnels](#renderer-prerequisites-for-decks-and-tunnels)) |
| Terrain and draping | [3D depth range for custom layers](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#3d-depth-range-for-custom-layers) | done in core (`CustomLayerRenderParameters::depthRangeFor3D`); not yet on the iOS/Android custom-layer APIs |
| Terrain and draping | [Clip distances (`setNearFarZ`)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#clip-distances-setnearfarz) | done (iOS/Android; see [Plan view](#plan-view-field-of-view-and-clip-distances)) |
| Terrain and draping | Field of view (GL JS `setVerticalFieldOfView`) | done (upstream's; iOS/Android; see [Plan view](#plan-view-field-of-view-and-clip-distances)) |
| Performance | [Clipping-mask reuse across sources, redrawing only missing masks](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#clipping-mask-reuse-across-sources-redrawing-only-missing-masks) | done (core; `PaintParameters::renderTileClippingMasks` keeps intact masks in `intactClippingMaskIDs` across sources and draws only missing masks, falling back to a full redraw on globe or overlapping tiles; Metal, OpenGL, Vulkan, WebGPU) |
| Performance | [Tile cache kept through a layer change](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#tile-cache-kept-through-a-layer-change) | done (core; `TilePyramid` increments `layoutGeneration` instead of clearing `cache` on `relayout`, keeps renderable tiles in `cache`, and lazily calls `setLayers` when a stale-generation tile returns) |
| Performance | [Parse a tile's layers as they are read (main thread)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#parse-a-tiles-layers-as-they-are-read-main-thread) | done (`VectorMVTTileData::getLayer` decodes only the requested layer, and `GeometryTile::setFeatureState` checks `states` before calling `getLayer`, caching the parsed layer across style layers that share a source-layer) |
| Performance | [Labels placed less often while the camera moves](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#labels-placed-less-often-while-the-camera-moves) | done (core; `PlacementController::placementIsRecent` doubles the update period when `isChanging() && !isScaling()`; Native's `getUpdatePeriod` already floors at 300 ms) |
| Performance | [Placement interval floor (`setPlacementInterval`)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#placement-interval-floor-setplacementinterval) | done (core `Map::setPlacementInterval`, iOS `MLNMapView.placementInterval`, Android `MapLibreMap.setPlacementInterval`; floors `PlacementController::placementIsRecent` except on a zero-duration forced placement) |
| Rendering | Multisample anti-aliasing of the screen pass (`antialiasingSampleCount`; the web's `canvasContextAttributes.antialias`) | done (iOS any time, memoryless Metal targets; Android at surface creation, EGL config; see [Anti-aliasing (MSAA)](#anti-aliasing-msaa)) |
| Performance | [Covering tiles shared between sources](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#covering-tiles-shared-between-sources) | done (core; per-frame `TileParameters::tileCoverCache` shared across sources in `TilePyramid::update`) |
| Performance | [Symbol layers indexed by source](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#symbol-layers-indexed-by-source) | not started |
| Performance | [Source features read a range at a time](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#source-features-read-a-range-at-a-time) | not started |
| Performance | [Layer programs link without blocking](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#layer-programs-link-without-blocking) | done (OpenGL ES / Android; `gl::Context` probes `GL_KHR_parallel_shader_compile`, `ShaderProgramGL` defers compile/link checks and reflection on screen-layer shaders in continuous mode while keeping mask, depth, terrain, prepare, and shadow-cast shaders synchronous; `DrawableGL` skips upload/draw until `isReady`, `RenderTarget` drops incomplete drape bakes, and `Renderer::Impl` requests follow-up frames while `hasProgramsPending()`) |
| Performance | Terrain + 3D Objects GPU, worker & memory optimizations (native-only) | done (iOS/Android; `ObjectOpaqueShader` without `discard` restores Early-Z/HSR on opaque/full-leaf object batches and guards `clumps()` in `ObjectShader`; `RenderObjectLayer` adds quantized frustum culling, order-independent `castHash` decoupling `origin`/LOD swaps from `RenderShading` invalidations, `elevationKeyForBox` + 5 cm tolerance in `restand()`, one-shot delayed wake for `leaveCheckAt`, depth-1 `FeatureCache::previous` capping, 0.25-span pan step + 350 ms moving-gather throttle; `objects::SourceFeature` drops trig round-trips in `polygons()`/`mercatorLines()` and filters `buildExclusions()` to tight polygon bounds; `ImageManager` + `GeometryTileRenderData::prepare` sync updated icons/patterns in O(delta) via a recent-update ring; Android `decodeImage()` decodes 8-bit RGB/RGBA PNGs natively with zlib instead of JNI `BitmapFactory`; `RenderTerrain` shares static mesh VBO across tiles, uses a dedicated `32×32` depth mesh into a half-res depth target skipped below 5° pitch, reduces `relief_shade()` from 16 to 8 VTFs via diagonal-pair DEM reads, and lowers `drapeMaxAnisotropy` to 4; GLES orphans `StreamDraw` instance VBOs before `glBufferSubData`, skips `glInvalidateFramebuffer(GL_DEPTH_ATTACHMENT)` on depth-only shadow FBOs, and clears fullscreen shading blur targets; Metal batches all offscreen passes into one shared per-frame `MTLCommandBuffer`; `util::tileCover` caps per-tile `overscaledZ` at `max(overscaledZoom, ceil(maxZoom))`, `SymbolLayout::boundedLineSpacing` floors overzoomed line-symbol spacing to cap dense tiles at 16,384 anchors/layer, and `MLN_SYMBOL_GUARDS` defaults off under `NDEBUG`) |
| Hiding without reload | [Muted layers](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#muted-layers) | done (iOS/Android; see [Hiding without reload](#hiding-without-reload)) |
| Hiding without reload | [Symbol clip at placement](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#symbol-clip-at-placement) | done (iOS/Android; see [Hiding without reload](#hiding-without-reload)) |
| Hiding without reload | [Extrusions dropped by a negative height](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#extrusions-dropped-by-a-negative-height) | done (iOS/Android; see [Hiding without reload](#hiding-without-reload)) |
| Shading | [Sun shadows and ground occlusion](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#sun-shadows-and-ground-occlusion) | done (iOS/Android; see [Shading](#shading)); casters other than extrusions through `ShadingCaster` (the 3D objects, see [3D objects](#3d-objects)); the wall shader is the built-in facades |
| Shading | [Ground occlusion handed to casters; shading textures on their own unit](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#ground-occlusion-handed-to-casters-shading-textures-on-their-own-unit) | textures bound per draw by sampler slot (done); the decks receive the occlusion and the sun's shadow (P9, see [Shadows and occlusion](#shadows-and-occlusion-p9)) |
| Shading | [Lamplight (light map from overhead, building spill)](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#lamplight-light-map-from-overhead-building-spill) | done (iOS/Android; see [Shading](#shading)): lit buildings' spill, and the lamps of objects and landmarks through `ShadingCaster::drawLights` |
| Shading | [Terrain relief shading](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#terrain-relief-shading) | done (iOS/Android; see [Terrain relief shading](#terrain-relief-shading)) |
| Bridge decks and tunnels | Deck data in: `BRM1`/`BDT1` decoding, field-20 pieces, the deck bucket (B9a phase P1; not a web fork feature, the web draws decks app-side) | done (P1) |
| Bridge decks and tunnels | The `parchment-decks` layer, deck shader, `Map::setDecks`, flat-bridge muting, palette from style metadata (B9a phase P3) | done (core, iOS/Android APIs; render-tested on Metal and on the Android emulator's OpenGL ES). See [Bridge decks](#bridge-decks) |
| Bridge decks and tunnels | Road beds and roofed decks carved; `DeckSurfaceIndex` (`deckSurfaceAt`, `deckStandOn`), objects standing on decks, raised overlay lines, road labels on the decks; the route overlay (`setDeckRoute`, travelled, laid spans); iOS/Android calls (B9a phases P5–P8) | done (core, iOS/Android APIs; render-tested on Metal against the web). See [Road beds and roofed decks](#road-beds-and-roofed-decks-p5) |
| Bridge decks and tunnels | Deck sun shadows cast, and the sun's shadow and ground occlusion received (B9a phase P9) | done (core; render-tested on Metal against the web). See [Shadows and occlusion](#shadows-and-occlusion-p9) |
| Bridge decks and tunnels | Tunnel walls cast sun shadows (`terrain.30`) and take the sun's shadow (`terrain.51`), as the web's `TunnelLayer` (`MeshShadow`, `receiveSun`) | done (core; render-tested on Metal). See [Tunnel cuts](#tunnel-cuts) |
| Bridge decks and tunnels | Tunnel cuts: the `parchment-tunnels` layer, portal meshes, the stencil sequence, tunnel carving, flat-tunnel muting, `Map::setTunnels` (B9a phase P4; the web draws them app-side) | done (iOS/Android APIs; render-tested on Metal and on the Android emulator's OpenGL ES). See [Tunnel cuts](#tunnel-cuts) |
| Globe | Upstream globe (`release/2026.11.2-globe`: the `projection` root property, vertical-perspective camera, subdivided tile meshes, globe placement and queries) | done (merged; iOS/Android; render-tested on Metal). See [Globe](#globe) |
| 3D objects | The web app's object layer (`web/src/lib/map-objects`): furniture, street trees and rows, woods, shrubs, flower beds, solar arrays, fences, walls, hedges, guard rails, catenary, power lines, sport props, golf flags, road fixtures; their sun shadows and ground occlusion (B9; the web draws them app-side) | done (core, iOS/Android APIs; render-tested on Metal against the web). See [3D objects](#3d-objects) |
| 3D objects | Landmarks (`landmarks/landmark-layer.ts`): models from Barrelman's placements replacing their buildings, textures and alpha masks, glass, windows, neon, lamps, floodlights, door glows and sign halos, rigid animation, shadows and ground occlusion (B9) | done (core, iOS/Android APIs; render-tested on Metal against the web), with the terrain filled under flat models, lamp pools and bulb glows, objects on their lawns and landmarks lingering as they leave. See [3D landmarks](#3d-landmarks) |
| 3D objects | Objects' lamplight, lamp pools and glows, plant growth and leaving, flag flutter | done but flutter (iOS/Android; see [3D objects](#3d-objects)) |
| Sources | `promoteId` on vector sources (a feature's id read from a property, by source-layer) | done for inline tilesets (iOS/Android). See [3D landmarks](#3d-landmarks) |
| 3D objects | Vehicle puck (the web app's guidance `VehicleLayer`, `web/src/services/guidance/vehicle-layer.ts`): the hatchback, SUV, pickup and bike models, their on-screen scale, shadow and lighting, drawn over every layer (B9) | done (core, iOS/Android APIs; render-tested on Metal against the web). See [Vehicle puck](#vehicle-puck) |
| Globe | Parchment globe sky (the web app's `GlobeSky`: space, sun, stars, Milky Way, atmosphere, night side and city lights, moon, ocean glint, clouds) | done (core, iOS/Android APIs; render-tested on Metal against the web). See [Globe sky](#globe-sky) |
| Imagery | Photorealistic 3D Tiles (the web app's `PhotorealisticLayer`): a `3d-tiles` source and `mesh-3d` layer, Draco glTF, screen-space-error selection, ground alignment, depth clears, Google's credits | in progress (core and SDK credit APIs; device checks pending). See [Photorealistic 3D](#photorealistic-3d) |

## Ported features

### Line ext buffer: variable offset, eased offset on vector tiles, clipped lines, rounded corners

Ports the web doc's first three transit-line features, plus the upstream GL JS line-offset fixes they are tested
against and that Native did not have yet: offset joins (#8570), the near-join vertices of sharp corners (#9092) and dashes
measured along the offset line (#9094). Their render tests (`line-offset/loop`, `matches-offset-geometry`,
`sharp-corners-*`) are upstream GL JS's, as are `fill-extrusion-rounded-corner-distance/*` (#8007, #8155, #8534).

**Buffers.**

- `LineLayoutVertex` gains `a3`, `attributes::offset_normal` (`Byte2`): the vector `line-offset` moves the vertex along,
  scaled by 63 like the extrude. 8 to 12 bytes per vertex; fill outlines share the type and grow with it. The direction
  bits stay in `a_data.z`, which the Vulkan and WebGPU shaders still read.
- `LineBucket::sharedExtVertices` (`LineExtLayoutVertex`, one float, `a_line_offset`) is the second per-vertex buffer,
  created only when a layer's `line-offset` reads `line-progress`. GL JS's ext buffer also carries `a_uv_x` and
  `a_split_index`; Native's gradient reads progress from `linesofar`, so the offset was its only member until line
  elevation appended `a_elevation` (see [Line elevation](#line-elevation)).
- `LineBucket::sharedOffsetDistances` (`LineOffsetDistanceVertex`, one float, `a_offset_distance`), created only when a
  layer has `line-dasharray` and a `line-offset` that is not 0, filled by reading the line's vertices back after
  `PolylineGenerator` adds them, as GL JS's `addOffsetDistances` does.
- With rounded corners under Metal's instanced extrusions, `FillExtrusionLayoutVertex` gains `a4`,
  `attributes::wall_normals` (`Byte4`, ×127) after terrain's centroid: the normals at the start and end of the wall to
  the next vertex, zero for a wall that keeps its own. 12 to 16 bytes per vertex in instancing builds; the shaders'
  `OutlineInstance` (Metal, and Vulkan for the stride) carry it. The non-instanced (OpenGL) path already has a
  per-vertex normal.

**Geometry.**

- `PolylineGenerator` computes each join's `offsetNormal = joinNormal * min(miterLength, 2)` and eases it to the vertex
  normal by `clamp((miterLength - 3) / 5, 0, 1)` at flip-bevel and round joins (and their near-join vertices), as GL JS
  does. Sharp-corner vertices 15 px either side of a corner use `offsetNormalNearJoin`. The layout callback takes the
  vector; `PolylineGeneratorOptions::vertexProgress` reports each vertex's progress along the whole line,
  `clipStart + (clipEnd - clipStart) * distance / total`.
- `LineBucket` evaluates the `line-progress` expression per vertex at the tile zoom, with the feature and canonical tile,
  caching by (feature, progress); NaN becomes 0. A line with neither `mapbox_clip_start` nor `mapbox_clip_end` (Native's
  geojson-vt names) gets the clip range `0..1` over the line the tile holds when the bucket has a variable offset, which
  also switches its `linesofar` to the clipped encoding, as in GL JS.
- `VectorMVTTileFeature::getGeometries` passes geometry through `fitToCoordinateRange`. Lines are cut with Liang–Barsky
  to `[-16384, 16383]`, the 15 bits a line vertex keeps once doubled into `a_pos_normal`, split where they leave and come
  back, cut points rounded half up and clamped; parts under 2 points are dropped. A feature with a point past int16 is
  decoded again at 32 bits instead of being dropped with an error; polygons and points are clamped to int16 with a
  warning (GL JS clamps them at 15 bits; here only lines have to fit 15).
- `roundPolygonCorners`, `tileUnitsForMeters`, `isBoundaryEdge`, `isEntirelyOutside` and `roundedWallNormals` in
  `tile/geometry_tile_data` are GL JS's `round_polygon_corners.ts` and `extent_bounds.ts`: corners beside a cut stay
  sharp, nearly straight corners stay, radius `min(d, 0.2·lenA, 0.2·lenB)`, `max(2, ceil(sweep / 30° - 1e-6))` arc
  steps, every vertex snapped to the grid (rounding half up), duplicates dropped, a collapsed ring left alone. Metres use
  GL JS's earth radius (6371008.8 m) at the tile centre. This replaces Native's earlier float version, which took tile
  units, drew 3 fixed arc points and rounded cut corners: `fill-extrusion-rounded-corner-distance` is now in metres, as
  the spec says.
- `line-rounded-corner-distance` rounds a `Polygon` feature's rings in `LineBucket::addFeature`, before line building.
- `effectiveRoundedCornerDistance(tileUnits, overscaling)` in `tile/geometry_tile_data` skips corner rounding when the
  screen-space radius (`tileUnits * overscaling`) is under 18 tile units (~1.1 CSS px at `EXTENT = 8192`, 90° sagitta
  <0.47 CSS px), avoiding 3–4× vertex/binder bloat on z14–z15 city tiles while preserving full smooth arcs at z16+ and
  on overzoomed tiles.
- `RenderFillExtrusionLayer::markLayerRenderable` and `evaluate` call `removeAllDrawables()` when `visibility` becomes
  `None`, freeing GPU VBOs and shading casts immediately when 3D buildings are toggled off.
- Every fill extrusion leaves a polygon wholly in the buffer to its own tile, and draws no walls for a ring wholly
  outside (from the terrain merge). A rounded one also leaves out walls along cuts and blends wall normals across
  shallow turns, as GL JS does; without rounding, cut walls are still drawn.

**Shaders** (`shaders/line*.vertex.glsl`, generated `include/mln/shaders/gl/line*.hpp`, `include/mln/shaders/mtl/line.hpp`,
`mtl/fill_extrusion.hpp`):

- All five line shaders replace the `a_direction` rotation with `offset2 = offset * a_offset_normal * scale * normal.y`.
- `LineShader` reads `a_line_offset` in place of the paint offset; `LineSDFShader` and `LineGradientSDFShader` measure
  dashes along `linesofar - offset / ratio * a_offset_distance`.
- Both optional attributes are left out the way a uniform paint property is: `RenderLineLayer` adds `a_line_offset` or
  `a_offset_distance` to `propertiesAsUniforms` when the bucket has no buffer for it, which defines
  `HAS_UNIFORM_u_line_offset` / `HAS_UNIFORM_u_offset_distance` and selects the shader variant without them. The debug
  tile-border polylines always use the variant without `a_line_offset`.
- GLSL locations: `a_pos_normal` 0, `a_data` 1, `a_offset_normal` 2, then `a_line_offset` or `a_offset_distance` 3; paint
  attributes follow (the `shader_info.cpp` lists are in location order). Metal: `offset_normal` and the optional
  attribute come after the paint attributes; `offset_normal` shares the layout buffer (`lineUBOCount + 0`), the optional
  one uses `lineUBOCount + 2`.
- The instanced extrusion shaders use `wall_normals` when it is not zero.

**Differences from GL JS.**

- GL JS draws the variable offset with its own program (`lineVariableOffset`); here it is the `HAS_UNIFORM_u_line_offset`
  permutation of `LineShader`. Priority is unchanged in effect: dashed, gradient and pattern lines use the paint offset,
  which with `line-progress` unset evaluates at progress 0 (`line-progress` now reads 0 outside a line, as GL JS's
  `lineProgress || 0`; it used to be an evaluation error).
- Native's property conversion folded an expression with no zoom or feature dependency to a literal and asserted
  otherwise; one reading `line-progress` now stays an expression. `LineLayer::Impl::hasLayoutDifference` includes a
  changed `line-progress` offset, so editing it rebuilds the buckets that baked it.
- The bucket sees its layers as a map, so of several layers sharing a bucket with different `line-progress` offsets,
  the one first by layer ID supplies the values, where GL JS takes the first in style order.
- Clipping applies to MVT tiles only; MLT geometry is decoded elsewhere and is not clipped yet.

**Tests.** Render tests (Metal, `metrics/integration/render-tests`): `line-offset/{loop, matches-offset-geometry,
sharp-corners-bevel, sharp-corners-dasharray-gradient, sharp-corners-large-offset, sharp-corners-miter-limit,
sharp-corners-round}` and `fill-extrusion-rounded-corner-distance/*` keep GL JS's images; `houses` allows 0.2% for
Metal's wall-edge rasterisation (`nativeAllowedReason` in its metadata). `line-offset/line-progress` has no image in the
web fork, so its image, and those of the new `line-offset/line-progress-vector-tile` and
`line-rounded-corner-distance/polygon-outline`, are rendered by the web fork (`v6.20.0-transit.1-terrain.7`) in
Chromium, never by Native. `geojson/meter-grid.json` is in `metrics/cache-style.db` for the offline runner. Unit tests:
`test/renderer/line_bucket.test.cpp` (detection, per-vertex values, whole-line fallback, offset distances against GL JS's
expected values, outline rounding) and `test/tile/geometry_tile_data.test.cpp` (clipping, clamping, rounding, wall
normals). The OpenGL backend cannot run here (its shaders are GLSL ES 3.00, which macOS's OpenGL does not take); the
generated line shaders were compiled and linked in WebGL2 for every permutation, with attribute locations checked
against `shader_info.cpp`, but are not render-tested until Android runs them.

### Symbol attributes

Upstream GL JS's `symbol-height-offset` and `symbol-height-anchor` (#7827), with the web fork's per-feature
`symbol-height-anchor`, its `symbol-elevation-profile` and its `symbol-anchor-offset` (+ `-alignment`). Metal and
OpenGL ES are both run by the render tests (GL ES through ANGLE on the Mac, matching Metal's images; see
"OpenGL ES on the Mac" under [Frame time](#frame-time)), and the apps run it on Android devices.

**Layout.** `SymbolLayout::addFeature` evaluates per feature, at the tile zoom: `symbol-height-offset`,
`symbol-height-anchor` (`ground` → 1, `absolute` → 0), `symbol-anchor-offset` and `symbol-elevation-profile`. A profile
is parsed with `util::parseElevationProfile` (`src/mln/util/elevation_profile.cpp`, the `line-elevation-profile` format;
line elevation should reuse it rather than parse its own). For each anchor, `util::nearestOnRun` takes the run passing
within 16 tile units (`profileReach`); on a run the symbol's height is the run's height interpolated there, ground for a
`~` run, and the layer's two height properties are not read. `SymbolInstance` keeps the result as a `SymbolHeight
{offset, ground}` and the anchor offset in pixels; every `PlacedSymbol` copies the height.

**Vertex layout.** Two attributes are appended to the symbol layout vertex, after the existing ones:

| Attribute | Type | Value |
|---|---|---|
| `a_height_offset` (`attributes::height_offset`) | `float ×2` | `[metres, 1 over the terrain / 0 over sea level]` |
| `a_anchor_offset` (`attributes::anchor_offset`) | `int16 ×2` | `round(symbol-anchor-offset × 16)`, 1/16 px |

- OpenGL (one vertex per corner): `pos_offset, data, pixeloffset, height_offset, anchor_offset`, 36 bytes; GLSL
  locations 5 and 6 in `symbol_icon`/`symbol_sdf`, 4 and 5 in `symbol_text_and_icon` (bound by name in
  `gl/shader_info.cpp`).
- Metal and Vulkan (one instance per quad): `pos_scale, offset_tltr, offset_blbr, texture_rect, pixeloffset, size_sdf,
  height_offset, anchor_offset`, 56 bytes. The Metal shaders read the buffer as a struct (`float height_offset[2];
  short2 anchor_offset;`, arrays so the `float2` does not align to 8); the Vulkan struct grows to the same stride but
  its shaders do not read the new fields. `gfx::VertexType` takes up to eight attributes for this.
- The collision debug vertex gains `height_offset` too (`collision_box`/`collision_circle`), so the debug boxes are
  drawn at the symbol's offset. They still ignore the terrain under them, as before.

**Uniform.** `symbol-anchor-offset-alignment: map` is `SymbolEvaluatedPropsUBO.anchor_offset_is_map`, in the slot that
was `pad1` (same size, so Vulkan and WebGPU, which still call it `pad1`, keep their layout). The tweaker evaluates the
property at the current zoom and rebuilds the buffer when it changes. The Metal vertex functions now bind that buffer.

**Shaders** (`shaders/symbol_*.vertex.glsl`, `include/mln/shaders/mtl/symbol.hpp`, all three programs):

```glsl
float ground_ele = get_elevation(a_pos, ...);                     // 0 without terrain
float ele = a_height_offset.x + a_height_offset.y * ground_ele;
// projectedPoint, the rotation probe and the label-plane position all use ele
visibility = calculate_visibility(ele < ground_ele ? u_matrix * vec4(a_pos, ground_ele, 1) : projectedPoint, ...);
vec2 anchor_shift = a_anchor_offset / 16.0;
if (u_anchor_offset_is_map && !u_pitch_with_map && length(anchor_shift) > 0) {
    // probe one tile unit along the vector at the anchor's height, keep the length in pixels
    angle = atan((sb.y - sa.y) / u_aspect_ratio, sb.x - sa.x);
    anchor_shift = vec2(cos(angle), -sin(angle)) * length(anchor_shift);
}
gl_Position = u_coord_matrix * vec4(label_plane_anchor + rotation_matrix * glyph_offset + anchor_shift, z, 1);
```

`u_matrix` already carries `text-translate`, so the probe starts at the translated anchor as in GL JS. The Metal
`symbol_text_and_icon` vertex function also now reads the DEM and depth textures from slots 2 and 3, where the shader
binds them (it read slots 1 and 2, the icon atlas and the DEM).

**Placement** (`text/placement.cpp`, `layout/symbol_projection.cpp`). `SymbolElevation` (`layout/symbol_height.hpp`)
is GL JS's `getSymbolElevation` as a function pointer for the existing `const SymbolElevationFn*` parameters: null at sea
level, the terrain sampler for a symbol on the ground, otherwise a sampler adding the offset (or the offset alone when
absolute). `Placement::placeSymbol`, the variable-anchor update and `reprojectLineLabels` build one per symbol, so
collision boxes, variable anchors and glyphs along a line are projected at the symbol's height. For a non-zero anchor
offset, `SymbolShift` translates the tile matrix (and the text and icon label-plane matrices) by the offset in tile
units at the camera zoom, turned by the bearing for viewport alignment (`RenderTile::translateVtxMatrix`, the
`text-translate` math GL JS's placement uses), and samples the terrain under the shifted anchor. As in GL JS, this
follows the bearing but not pitch foreshortening.

**Differences from GL JS.**
- GL JS also keeps tiles under raised symbols from being culled near the horizon (#8319, #8424, `maxHeightOffset`).
  Native's tile cover does not, so a symbol raised high over a tile that drops out of the cover disappears with it.
- Debug collision boxes are drawn from the tile at the symbol's offset (GL JS draws the placed screen boxes), so they do
  not follow the terrain or the anchor offset.
- `RenderSymbolLayer::captureRenderedFeatures`, which mirrors the vertex shader on the CPU, adds the offset and the
  raw viewport anchor shift, without terrain or map alignment.

**Tests.** Unit: `ElevationProfile.*`, `SymbolElevation.*`. Render tests, macOS Metal:
- From upstream GL JS: `symbol-height-offset/collision-with-grounded-symbol`, `symbol-height-offset/elevated-symbol-above-horizon`
  (its DEM tile added to `cache-style.db`) and `terrain/symbol-height-{offset,offset-building,offset-occluded-ground,anchor-ground,anchor-absolute}`,
  taken off `platform-all.json`'s ignores. The terrain five carry an `allowed` for the draped raster or the far horizon,
  which native's tile cover draws differently (see each test's `description`); their symbols match pixel for pixel.
- New, since neither upstream nor the web fork has render tests for these: `symbol-anchor-offset/{viewport,map,pitch-alignment-map,collision}`,
  `terrain/symbol-height-anchor-per-feature` (includes a symbol below the ground) and
  `symbol-elevation-profile/{point,line}`. Their `expected.png` were drawn by the web fork (`maplibre-gl` at
  `v6.20.0-transit.1-terrain.7`, the copy Parchment's web app installs) in headless Chromium with the render-test
  fixtures from `cache-style.db`; the same harness reproduces upstream's `expected.png` for the ported tests to within
  0.01% of the pixels.
- Not ported: `projection/globe/symbol-height-offset-{behind-horizon,tile-retention}`. The globe draws a symbol at its
  `symbol-height-offset` over sea level, but the terrain stands aside there (see [Globe](#globe)), and the second needs
  the tile retention above.

### Line elevation

The web doc's four line elevation features: profiles, datum heights and `line-pitch-alignment`, the draw order, and
profile point snapping with run paths. Metal and OpenGL ES are both run by the render tests (GL ES through ANGLE on the
Mac, matching Metal's images), and the apps run it on Android devices. With terrain off, or for a layer without a profile, the
line is built and drawn exactly as before.

**Layout** (`LineBucket`, `util/elevation_profile.cpp`). A bucket is elevated when `line-elevation-profile` is an
expression or a non-empty constant (`LineLayer::Impl::isElevated` asks the same of the layer). Per feature the profile
is evaluated and parsed with `util::parseElevationProfile` (shared with `symbol-elevation-profile`). Each line is cut by
`util::subdivideLine` at 64 cells per tile side (GL JS's `subdivideVertexLine`; Native has no globe, so 64 is always the
granularity), then `util::elevateLine` places the run points on it (GL JS's `elevateLine`: snapping within 8 tile units
of a vertex, interpolation by distance between points of one run, and run paths within a reach of 4 m,
`tileUnitsForMeters` from `line-rounded-corner-distance`). The new vertices are truncated to `int16`, as GL JS's
`x << 1` packs them, before `PolylineGenerator` builds the line. The generator's `vertexSource` callback (it replaced
`vertexProgress`) reports each vertex's progress, the index of the line vertex it belongs to, and the normal it is
extruded along: the normal passed to `addCurrentVertex`, or the join's bisector for a round join's fan, which gives the
tangent `(n.y, -n.x) / |n|` as GL JS's `setTangent` does.

**Buffers.** `LineExtLayoutVertex` is `[a_line_offset (float), a_elevation (float x4)]`, 20 bytes, filled when the
bucket has a `line-progress` offset or is elevated; `a_elevation` is `[metres, share of the terrain (0 absolute, 1 `~`
or off a run), tangent.x, tangent.y]`. GL JS's ext buffer is 28 bytes (it also holds `a_uv_x` and `a_split_index`).
`a_line_offset` is bound only for a `line-progress` offset, so a raised line that does not need it keeps its paint
offset. Each line drawable UBO ends in a `LineElevationUBO` (48 bytes: the tile's DEM coordinates, unpack vector,
dimension, exaggeration, whether a DEM is bound, and the pass), so the drawable UBOs grow to 144 (line, gradient), 160
(pattern) and 176 bytes (SDF); the Vulkan and WebGPU structs are padded to the same stride but do not read it.
`LineEvaluatedPropsUBO::pad1` is now `viewport_aligned` (`line-pitch-alignment: viewport`).

**Shaders** (`shaders/line*.glsl`, `_prelude.*.glsl`, `include/mln/shaders/mtl/line.hpp`, all five line programs). A
bound `a_elevation` selects the variant, the way `a_line_offset` does: without it the layer adds `a_elevation` to
`propertiesAsUniforms` and the shader is compiled with `HAS_UNIFORM_u_elevation`, which is GL JS's `LINE_ELEVATION`
left undefined. The raised variant samples the DEM under the line's centre with `get_elevation` (texture
`idLineDEMTexture`, bound by the tweaker from `RenderTerrain::getTerrainData`) and projects the vertex with
`elevated_line_vertex`: elevation `h × exaggeration + share × ground`, depth from a second projection 2 m higher
(`LINE_ELEVATION_DEPTH_BIAS`), `v_lift = elevation − ground`, and for `viewport` alignment the extrusion laid along and
across the line on screen from two probes 8 tile units ahead and beside (`line_viewport_extrusion`; Native's
`units_to_pixels` stands in for GL JS's `u_viewport_size / 2`). `v_gamma_scale` is computed from the raised positions,
or 1 for viewport alignment. Every fragment shader first discards outside its tile (`[0, 8192]²`) and on the side of the
terrain its pass does not draw (`elevated_line_fragment` / `elevated_line_discards`). GL JS selects the pass with
`LINE_UNDERGROUND` / `LINE_OVERGROUND` / `LINE_VIEWPORT` defines; here the pass is `LineElevationUBO::pass` (0 whole,
1 underground, 2 overground) and alignment `viewport_aligned`, so a layer has one raised variant. GLSL: `a_elevation`
is at location 4 in `line` and the SDF programs, 3 in gradient and pattern; Metal: the last attribute of each program,
in buffer `lineUBOCount + 3`. The line's tile matrix is the camera's (not the drape's), not near-clipped, and on Metal
its clip z is remapped to `[0, 1]` like the terrain mesh it is depth tested against.

**Draw order.** With terrain on, `RenderLineLayer` builds a raised line's tiles twice: an underground drawable
(`RenderPass::Translucent`, depth off) and an overground one (`RenderPass::Overground`, a new pass bit, depth `LEQUAL`
read-only in the 3D range), both 3D with the stencil off, sharing the bucket's buffers. `line-depth-occlusion-factor: 0`
builds one whole drawable instead, in the overground pass with depth off. The layer group is taken out of the drape
(`LayerGroupBase::setRenderToTerrain(false)`) and marked `drawsOverground`. In the translucent pass the renderer finds the
last group whose layer `is3D()` (fill extrusions, 3D plugin layers): an elevated group before it draws its underground
pass in place and its overground pass right after that group, in style order; one after it, or with no 3D layer, draws
both in place. Turning terrain on or off, or crossing `line-depth-occlusion-factor` 0, rebuilds the layer's drawables.
A bucket laid out before the layer took its profile is skipped while terrain is on, as in GL JS.

**Differences from GL JS.**
- Ramps and the terrain followed between vertices come from the cells of the tile the line is in; Native's tile cover
  under pitch differs (see Terrain), so a ramp left to the subdivision can bend at a different place. Profiles that spell
  out their ramps as run points, as Parchment's do, are unaffected.
- `v_tile_pos` leaves out `line-translate` (Native carries it in the matrix), so a translated raised line clips at its
  untranslated tile edge.
- On the globe an elevated line is drawn on the ground (see [Globe](#globe)), so the web's growing depth bias
  (`10000 × u_projection_transition`) has nothing to do.
- The tangent carried over a zero-length normal starts afresh for each line rather than each bucket.

**Shader variant keys.** A variant is named by `util::order_independent_hash` of the attributes it leaves out. With
`a_elevation` the line programs reach 11 and 12 attributes, and the old sum-xor-product hash gave two different subsets
of `LineShader` and `LinePatternShader` the same key, which would hand one variant's program to the other
(`OrderIndependentHash.Shaders` caught it). The hash is now a sum of each id passed through SplitMix64's finaliser,
still independent of order, with no collision over any subset of ids up to 22.

**Tests.** Unit: `ElevateLine.*` (GL JS's `line_elevation.test.ts` cases: run points inserted and interpolated, points
off the line ignored, snapping onto a vertex and a sliver from one, run paths for a piece holding none of a run's
points, no interpolation across runs), `SubdivideLine.CutsTheLineAtEachCellBoundary`,
`LineBucket.ElevationProfilePacksHeightsAndDirection`, `LineBucket.FlatLineHasNoExtBuffer`. The web fork has no render
test for line elevation, so these are new, with `expected.png` drawn by the web fork (`maplibre-gl` at
`v6.20.0-transit.1-terrain.7`) in headless Chromium from the `cache-style.db` fixtures, over the Dead Sea escarpment DEM
the terrain symbol tests use. All pass on the macOS Metal runner at the default threshold:
- `line-elevation/absolute` (a 250 m deck over a cliff), `line-elevation/terrain-off` (the same layer, flat),
  `line-pitch-alignment/viewport`;
- `line-elevation/draw-order` (a tunnel and a viaduct before two extrusions: the terrain does not hide the tunnel, the
  extrusion in front of it does, and the viaduct passes in front of the one behind) and
  `line-depth-occlusion-factor/zero` (the same, drawn over both);
- `line-elevation/run-path` (a raised piece in tiles holding none of its run's points), and the same line through the
  other programs: `line-elevation/{dasharray, gradient, gradient-dasharray, pattern}`.

### Line occlusion opacity

The web's `line-occlusion-opacity` (Mapbox GL's property): the parts of a line hidden behind 3D features nearer the
camera (extrusions, 3D layers, decks, landmarks, objects, and with terrain on the terrain) are drawn at that opacity
instead of not at all. Paint, float 0–1, default 0, transitionable, zoom expressions, data-constant
(`scripts/style-spec-parchment.mjs`). The rest of the line is drawn as before. Off on the globe.

**Calls.** iOS `MLNLineStyleLayer.lineOcclusionOpacity` (`NSExpression`, generated by Bazel); Android
`PropertyFactory.lineOcclusionOpacity(Float)` / `LineLayer.getLineOcclusionOpacity()`; core
`LineLayer::setLineOcclusionOpacity`; JSON `"line-occlusion-opacity": 0.5` through `setLayerPropertiesFromJSON` or a
style.

**Layout.** A bucket whose layer has a value above 0 at its zoom (`LineBucket::isOccluded`) is built as an elevated one
with no runs: cut at 64 cells per tile side, with the ext buffer filled, every vertex at height 0 and a full share of
the terrain. That is the web's `LINE_GROUND` define, carried in the buffer instead of a shader variant, so Native's
line programs are unchanged. Turning the value on or off lays the layer out again
(`LineLayer::Impl::hasLayoutDifference`); a bucket laid out before has no ext buffer and draws no hidden parts.

**Drawing** (`RenderLineLayer`). One more drawable per tile, built as the overground pass of an elevated line (the
raised variant with `a_elevation` bound, `is3D`, stencil off, `LineElevationUBO::pass` 2 so an underground stretch is
discarded), in a new pass, `RenderPass::Occluded`, with the depth override `Greater`, read-only, over the whole 3D range.
Its line is pulled 2 m toward the camera (`LINE_ELEVATION_DEPTH_BIAS`), so the ground or deck under it fails the test and
only what stands in front passes. The opacity rides the tile fade: the tweaker writes
`tile_fade_remaining = 1 − tileFade × line-occlusion-opacity` for that drawable, which the five line fragment shaders
already multiply in. With terrain off the tweaker binds a 1×1 texture as the DEM, which the shader does not sample
(`dem_enabled` 0). `line-depth-occlusion-factor: 0` (never hidden) builds none.

**Order** (`RendererImpl`, translucent pass). The last group whose layer `is3D()` is found with terrain on or off. A
group with `drawsOccluded()` is queued where it stands, draped or not; once the loop has passed both the group and the
last 3D group, the queue is drawn in style order with `RenderPass::Occluded`, after the deferred overground lines. A
draped group's tweaker runs every frame while it draws hidden parts, since that drawable is on screen, not in the drape.

**Differences from the web.** The web draws a flat line's hidden parts with terrain off at the far end of the 3D depth
range, and a draped one with `LINE_GROUND`; Native draws both as the ground-lying elevated line above, so with terrain
off it compares real depths. The pictures match (render tests below).

**Tests.** `render-tests/line-occlusion-opacity/{default, literal, above-extrusion, zoom-function, line-opacity,
gradient, terrain, terrain-elevated}`, the web fork's tests, against images drawn by the web fork
(`render-web-reference.mjs`). The flat ones allow 0.8% of pixels: Native draws the near extrusion's left wall, which the
web leaves out at that view, in the occlusion-free `default` too. Unit: `LineBucket.OccludedLineIsCutFinelyOnTheGround`;
the property in `StyleParser.ParchmentForkProperties` and the runtime-layer style test.

### Terrain parity: layout zoom and the camera

Fixes found comparing iOS against the web with terrain on.

**Layout zoom under terrain.** GL JS's Mercator cover gives every tile its own zoom (`createCalculateTileZoomFunction`)
whenever terrain is present, and a vector or GeoJSON tile past its source's max zoom is laid out at that zoom
(`reparseOverscaled`: `overscaledZ = max(z, desired zoom)`). Native laid every such tile out at the centre's zoom. At the
Brooklyn Bridge (z16.5, pitch 60, over the z14 basemap) the tiles under the camera want 17, where the `Road labels`
layer's `text-transform: ["step", ["zoom"], "none", 17, "uppercase"]` turns to capitals, so the web drew `BROOKLYN
BRIDGE` and Native mixed case, and the `DUMBO/Fulton Ferry` station label, missing from Native's layout, now shows.
- `TileCoverParameters::overscaledZoomPerTile`: a tile at the cover's deepest zoom gets `max(z, floor(desired))`
  (rounded for raster), `desired` from `TileZoomFunction` on the tile's flat box, the same as the `Adaptive` cover's
  split test. `TilePyramid` sets it for vector, GeoJSON, annotation and custom-geometry sources while terrain is on, or
  with `TileLodMode::Adaptive`. Layout properties are evaluated at the tile's `overscaledZ`, so labels under the camera
  take their z17 values and the far ones their coarser ones, as on the web.
- Vector, GeoJSON, annotation and custom-geometry sources now also take the tiles of that per-tile cover under
  terrain ([Label placement](#label-placement)). Raster drapes and the DEM keep Native's cover: on the `Adaptive` cover
  raster drapes got very coarse far tiles and uncovered ground (8 terrain render tests failed), and with the mesh on it
  too a fast fling carried the eye onto DEM the elevation index did not hold
  (`TerrainCamera.AFlingUpAClimbKeepsTheEyeOverTheGroundInTheSameUpdate`).
- Road casings at Grandfather Mountain: the web's thinner, greyer major roads are its relief shading (`shading: 2.5` in
  Parchment's `controls.json`), which darkens the white casing; it is not drawn here yet (B6). With shading 0, and with
  terrain off, both engines draw the casings at the same width and colour.
- Test: `TileCover.OverscaledZoomPerTileKeepsTheTilesAndVariesTheirZoom` (the Brooklyn view: the same tiles, some at
  17, some below 16). The terrain, line-elevation and symbol render tests pass unchanged.

**Terrain removed with the centre clamped.** GL JS's `applyTerrainChange` puts a clamped centre at elevation 0 and keeps
its centre and zoom (`setViewElevation(0)`); setting terrain again lifts it back the same way. Native's return to sea
level kept the *view* instead, moving the centre along the line of sight by `h × tan(pitch)` and lowering the zoom (2.3
km north at 36.1, -81.81, z13, pitch 60), and the clamp then lifted the centre without moving it back, so every off/on
cycle moved the camera further. `Map::Impl::returnCenterToSeaLevel` now keeps the centre and zoom when
`centerClampedToGround` is on; unclamped, it still keeps the view (upstream's behaviour for a centre a gesture anchored,
which GL JS does not have). Test: `TerrainCamera.TerrainOffAndOnLeavesTheCameraWhereItWas` (three cycles, centre,
zoom, pitch and bearing unchanged, the eye back where it started).

**The near plane under terrain** (`terrain.40`). GL JS draws with a near plane of a fiftieth of the view's height
(`transform.ts`: `nearZ = height / 50`); Native's drawn projection used one pixel. Off terrain the extrusions, objects
and landmarks take the near-clipped matrix, but on terrain everything 3D takes the drawn one, which pressed the ground in
view into the last 0.05% of the depth range (0.99954 at the centre of a pitched z17 view). Float rounding in two
coplanar walls' vertices (a tower and its parts, each with its own facade) then outweighed their depth difference, and
Metal's 32-bit float depth showed it as brown speckles across the windows (ANGLE's 24-bit buffer a few); shading made
no difference. `TransformParameters::projMatrix` now uses `TransformState::getDrawnNearZ()` (height / 50); the
coordinate and query matrices keep upstream's one pixel, since a query point on a tile edge otherwise picked the
neighbouring tile's copy of a feature. The terrain symbol occlusion ramp, scaled for the one-pixel plane, is GL JS's own
500 per NDC unit again (`calculate_visibility`, both preludes; the `units_to_pixels_y` argument is now unread). Test:
`Transform.DrawnProjectionSpendsTheDepthRangeOnTheGroundInView` (the centre's depth under 0.995: 0.9922, from 0.99954). The render suites are
unchanged.

**A camera near the ground** (`terrain.47`). A fiftieth of the view's height is 1.8 m for the eye camera 1.5 m over
the ground (107° field of view), which cut away the ground at the bottom of the view (`TerrainDrape.AGroundEyeKeepsTheGroundBeforeItSharp`
drew it black). `getDrawnNearZ` is now the smaller of that and half the camera's height over the centre's ground plane
(`cameraToCenterDistance × cos(pitch)`) times the cosine of the view's half diagonal, at least one pixel: no point of
that plane in view is nearer than the height times that cosine. Higher cameras keep GL JS's plane. Test:
`Transform.DrawnNearPlaneStaysShortOfTheGroundUnderALowCamera`.

**The 3D layers off terrain** (`terrain.47`). Fill extrusions, objects, landmarks and the mesh drew off terrain with
`nearClippedProjMatrix`, whose near plane was a tenth of the camera's distance to the centre (about 4 m at z20). A
street-level camera in guidance lost the near part of every wall beside it and saw the bright ground through it, so the
buildings looked washed out next to the web's. That matrix now takes the drawn projection's near plane
(`getDrawnNearZ`), which is GL JS's for extrusions; the name stays for the layers that read it.

**Label differences that remain:** see [Label placement](#label-placement), which also covers the far-field cover
and the curving waterways once listed here.

### Building ground

The web fork's [building ground elevation](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#building-ground-elevation-from-a-cpu-computed-buffer-at-a-tile-agreed-anchor)
and [`fill-extrusion-ground`](https://github.com/alexwohlbruck/maplibre-gl-js/blob/v6.20.0-transit.1-terrain.7/FORK.md#fill-extrusion-ground-standing-at-the-anchor-instead-of-the-footprint).
Under terrain every fill-extrusion polygon stands on the lowest ground under its footprint, read once per change of the
drawn terrain on the CPU, at an anchor every tile holding a piece of it agrees on.

**Anchor (worker).** `fill_extrusion::terrainAnchor` (`renderer/buckets/fill_extrusion_anchor.cpp`) is the web's
`terrainAnchor` line for line: the bounds' centre snapped to the 8-unit grid with the 3-bit `reach` of each half extent
in the low bits, the edge or corner for a piece a tile edge cuts, no reach bits for `center`. A polygon whose bounds'
centre lies outside `[0, EXTENT)` is not added to the tile, terrain on or off; this replaces the fork's older rule
(drop a polygon whose outer ring lies wholly in the buffer), which `isEntirelyOutside` still applies after it, as GL
JS does. The anchor goes into the layout vertex's centroid slot (`a3` with instancing, `a4` without), and the bucket
keeps a run per polygon: its first vertex and its anchor.

**Ground (render thread).** `RenderOrchestrator::updateLayers`, after `RenderTerrain::update`, brings the terrain's
height index up to date (`updateElevationIndex`, so it holds this frame's mesh tiles) and calls
`RenderFillExtrusionLayer::updateGround`. For each tile's bucket, when the index changed, it hashes the index's mesh
tiles and DEM tiles (id and height copy) that overlap the tile widened by an eighth (the furthest reach); a new hash
reads every run again with `fill_extrusion::anchorElevation` (up to five samples, min and max), each sample through
`TerrainElevationIndex::getElevation`: the drawn mesh's height where a mesh tile covers the point, else the deepest DEM
tile, else 0. That is the ground the objects and landmarks stand on too. A run is rewritten only if its lowest or
highest moved by `anchorTolerance` (0.01 m); `center` writes highest = lowest − `groundClearance` (2 m). Any rewrite
bumps `FillExtrusionBucket::groundRevision`, which replaces the DEM texture in the shading's cast key.

**Buffer.** `FillExtrusionBucket::sharedGround`, a `VertexVector<FillExtrusionGroundVertex>` (`a_anchor_elevation`,
`Float2`: lowest, highest), created on the render thread while terrain is on and updated in place (its CPU copy is
kept). Bound as `idFillExtrusionAnchorElevationVertexAttribute` / `idShadingCastAnchorElevationVertexAttribute`: a vertex
attribute (GL location 3 or 2; Metal attribute 5 or 6 of the roof shaders at buffer `UBOCount + 2`, attribute 2 of the
cast roofs) and, for Metal's instanced walls, a per-instance attribute (9, 7 and 7 at buffer `UBOCount + 3`), which the
wall instance of vertex `i` reads as vertex `i`'s ground. The layer rebuilds its drawables when terrain turns on or off.

**Shaders.** GLSL `fill_extrusion`, `fill_extrusion_pattern` and `shading_cast`; MSL `stand_on_ground` and
`lifted_on_ground` in `MLN_SHADING_MSL_PRELUDE`, used by the four extrusion shaders and `cast_vertex`;
`GROUND_CLEARANCE` (2.0) in `_prelude.vertex.glsl` and the MSL prelude. With `ground = a_anchor_elevation × dem_enabled`:
`base = max(0, base) + ground.x − (base ≤ 0 ? 10 : 0)`, `height = max(0, height) + ground.x`, and for a grounded part
(`base ≤ 0`) `height = max(height, ground.y + GROUND_CLEARANCE)`. The casts leave out the 10 m basement, as the web's
depth shader does. The vertical gradient and the shading's wall coordinates keep the feature's own heights.

**Differences from GL JS.**
- The ground is read off Native's terrain mesh (piecewise linear between its vertices) where GL JS reads the DEM
  bilinearly in the drawn tile; they differ by centimetres at the mesh's resolution.
- No per-bucket key string: the index's identity, then the hash of the tiles around the bucket, decide a re-read.
- Vulkan and WebGPU (not maintained) still sample the DEM in the shader, now at the anchor point, without the reach or
  the clearance.

**Tests.** Unit: `FillExtrusionAnchor.*` (the web's `fill_extrusion_anchor.test.ts`), `FillExtrusionBucket.*` (anchors
on the vertices, `center` without reach, the tile holding the centre draws the polygon, ground per polygon, rewritten
only where it moved). Render tests on Metal, graded against the web fork's own renders
(`scripts/parchment/render-web-reference.mjs`), whose committed images for the terrain extrusion tests are still
upstream GL JS's centroid ones: `terrain/building-ground` (new: a hillside with a tile-straddling building, a short
one, a raised part, a `center` slab, and the shading; 0.02%), `terrain/fill-extrusion-multiple` (0.005%),
`terrain/fill-extrusion-multipolygon` (0.13%, the drape's ridge lines), and `shading/terrain` (7.8% before, 0.003%
now, allowed down from 8.5% to 0.05%). `terrain/fill-extrusion` now uses the clamped camera and the web's image; its
buildings match but its far ridge does not (ignored, B8). `terrain/fill-extrusion-occluded` (native only) allows the
block's lower top (0.27%). `terrain/symbol-height-offset-building` takes the web fork's render too (its building
stands lower; the allowance stays the drape's). The tile rule changes two upstream pattern tests whose buildings sit on
tile edges: `fill-extrusion-pattern/tile-buffer` and `global-state` keep their Native images, which hold a copy from
every tile, and allow the walls whose pattern now starts elsewhere along the ring (4.7% and 10.3%); the web fork's renders
draw those walls as the fork does but sample patterns differently, 3 to 5% on every pattern test.

### Symbols and fading

The web doc's horizon fade, terrain haze, decal icons and tile fade-in (its fourth, distant label gamma precision, is
under [Plan view](#plan-view-field-of-view-and-clip-distances)). Metal and OpenGL ES are both run by the render tests
(GL ES through ANGLE on the Mac, matching Metal's images), and the apps run it on Android devices.

**Metadata.** Native dropped a layer's `metadata`. The layer conversion now passes it to `Layer::setProperty("metadata",
…)`, which keeps the three keys as `style::LayerMetadata` (`include/mln/style/layer_metadata.hpp`) on `Layer::Impl`;
`Layer::getMetadata`/`setMetadata` read and set it, and a change reaches the renderer like any other layer change. Other
keys are ignored and the object is not kept, so `Layer::serialize` leaves it out. Values as GL JS reads them:
`parchment:decal` is JavaScript truthiness (`true`, a non-zero number, a non-empty string, an object or array);
`parchment:horizon-fade` turns the fade off only for exactly `false`; `parchment:tile-fade` is a duration in
milliseconds when it is a positive number, otherwise off.

**Horizon fade** (lines, symbols, circles; on unless `parchment:horizon-fade: false`). Every stage uses
`horizon_fade(distance) = 1 - smoothstep(2.5, 5.0, distance)`, `distance` being clip w over the camera-to-centre
distance (`GlobalPaintParamsUBO.camera_to_center_distance`), defined in `_prelude.{vertex,fragment}.glsl` and
`mtl/common.hpp`. GL JS compiles a `HORIZON_FADE` variant per layer; here the layer's evaluated-properties UBO carries a
flag, so no program count grows:
- `LineEvaluatedPropsUBO` grows from 48 to 64 bytes: `horizon_fade` (float) and three pads. All five line programs pass
  `v_horizon_distance` (`highp`; Metal `horizon_distance`) from the vertex stage, clip w over the centre distance or 0
  for a layer that does not fade, and multiply the premultiplied colour by `horizon_fade` of it last, before
  `OVERDRAW_INSPECTOR`. Clip w is affine in the vertex, so the interpolated varying is the per-fragment value GL JS
  takes from `1 / gl_FragCoord.w`. A draped line is drawn with an orthographic matrix (w = 1) and does not fade, as in
  GL JS; the terrain haze covers it. The debug tile-border lines leave the flag 0.
- `SymbolEvaluatedPropsUBO.pad2` is `horizon_fade` (int, same size; Vulkan and WebGPU keep `pad2`). The three symbol
  programs multiply the fade opacity by `horizon_fade` of the anchor's projected w, and, with the fade on, move a
  symbol whose `opacity × fade × visibility × horizon` is under 0.1 out of clip space, as GL JS does (GL JS does so
  for every symbol, #7364; Native never had the cut-off, and a layer that opts out keeps Native's behaviour). The fade
  does not touch placement or collision.
- `CircleEvaluatedPropsUBO.pad1` is `horizon_fade` (int); the circle's visibility is multiplied by `horizon_fade` of
  its projected centre's w.

**Terrain haze.** The terrain colour pass mixes the drape toward a haze colour after the existing distance haze:
`color = mix(horizon_haze_color, color, horizon_fade(distance))`, in gamma space with alpha, `distance` passed from the
vertex stage (`v_horizon_distance`). `TerrainEvaluatedPropsUBO` grows from 64 to 80 bytes with `horizon_haze_color`
(premultiplied); the terrain program now binds `GlobalPaintParamsUBO` in both backends (GLSL declares it in
`terrain.vertex.glsl`, listed in `shader_info.cpp`). The depth pass declares the old 64 bytes and is unchanged. The
colour is the map's haze colour (`Map::setTerrainHaze`, upstream's stand-in for GL JS's sky `fog-color`, which Native's
style does not parse), whatever its range, so the apps pass the theme's fog colour there. Unset it is clear, and the
ground fades out over the band: that is what the web fork draws for a style without a `sky` too (its doc says white,
but `fog-color` evaluates to clear there), which the render test checks. Where the terrain mesh ends, Native draws the
background in the sky where GL JS leaves it clear; with Parchment's fog colour equal to its background, that does not
show.

**Decal icons.** `is_offset` (no perspective size boost) is set for a layer with `icon-offset` or `parchment:decal`, in
`SymbolLayerTweaker` from the layer's metadata at draw time, and in `captureRenderedFeatures`'s CPU copy of the
shader. No shader change.

**Tile fade-in** (fills and lines with `parchment:tile-fade`). `TileFades` (`renderer/tile_fades.{hpp,cpp}`), one per
fill and line layer, is GL JS's `TileFades` without the drape stamp:
- `RenderFillLayer`/`RenderLineLayer::prepare` call `TileFades::update` each frame with the layer's render tiles. The
  first time a tile with a bucket for the layer draws, it fades from now unless a loaded tile stands in for it
  (`isStoodInFor`): a parent up to 4 levels up, or any child, among the source's loaded tiles with a bucket for the
  layer (`RenderSource::getLoadedTilesWithBucket`, the pyramid's retained and held tiles, the counterpart of GL JS's
  in-view tiles; `Tile::hasBucket`). Factor `t² (3 − 2t)`, `t = (now − start) / duration`, at the frame's
  `UpdateParameters::timePoint`. A record undrawn for 3 s is dropped (checked every 3 s); a tile reloaded in place keeps
  its ID and does not fade again.
- `RenderLayer::isFadingTiles` keeps `RenderOrchestrator::hasTransitions` true, so the map draws another frame, while
  any tile is mid-fade.
- The tweakers write `1 − factor` per drawable as `tile_fade_remaining`, so a drawable built elsewhere (debug lines)
  draws whole: `FillDrawableUBO`, `FillOutlineDrawableUBO`, `FillPatternDrawableUBO`, `FillOutlinePatternDrawableUBO`
  and `FillOutlineTriangulatedDrawableUBO` reuse `pad1`; `LineGradientDrawableUBO`, `LinePatternDrawableUBO` and
  `LineSDFDrawableUBO` reuse `pad2`; `LineDrawableUBO` grows from 144 to 160 bytes (still within the 176-byte
  union Metal and Vulkan stride by). The vertex stage passes `v_tile_fade = 1 − tile_fade_remaining` (the drawable
  UBOs are vertex-only on Metal), and the fragment multiplies the premultiplied colour by it last, after the horizon
  fade.
- GL JS moves a fading opaque fill out of the opaque pass. Native's drawables draw every fill in the translucent pass,
  bottom-up with blending (an opaque one only writes depth), so there is nothing to move.
- Not ported: the drape. Native caches each drape and re-renders it only when its content signature changes, so a
  fading tile would be baked at whatever opacity it had. With terrain on (`LayerPrepareParameters::terrain`) every tile
  draws whole until B4 adds the fade to the drape's signature, as GL JS's fade stamp does. A still image (static or
  tile mode) also draws whole.

**Tests.** The web fork has render tests for none of these, so their `expected.png` are drawn by the web fork
(`maplibre-gl` at `v6.20.0-transit.1-terrain.7`) in headless Chromium from the `cache-style.db` fixtures; all pass on the
macOS Metal runner:
- `horizon-fade/{line,circle,symbol}`: rows at 68° of pitch, the left half fading, the right half with
  `parchment:horizon-fade: false`. `circle` allows 0.03% for Metal's antialiasing of circle rims (0.02% differ).
- `terrain/horizon-haze`: the drape at 70° over the Dead Sea escarpment hazing out (clear, no haze colour set).
- `decal/pitch-alignment-map`: map-pitched icons at 60°, decal and not.
- The haze changes upstream tests at steep pitch. `terrain/center-clamped-to-ground` (and its `platform-ios-metal`
  expectation), `terrain/symbol-height-offset-occluded-ground` and `symbol-height-offset/elevated-symbol-above-horizon`
  now hold the web fork's image; `center-clamped-to-ground` allows 0.25% for outline rasterisation.
  `terrain/fill-extrusion-multipolygon` takes the web fork's own render since B4 (see [Building ground](#building-ground)).
- Unit: `StyleConversion.ParchmentLayerMetadata`; `TileFades.*` (GL JS's `tile_fade.test.ts` cases: the fade over its
  duration, a parent or child standing in, the record forgotten after 3 s, and a fill in a continuously rendering map
  hidden by a long fade and whole after a short one). `TerrainHaze.*` (upstream's) now measure the range haze against
  the same view at range 0, since the horizon haze takes the haze colour too.
- Tile fade-in has no render test: the render runner cannot render continuously (`renderStill` refuses that mode), and
  a still image draws every tile whole.

### Label placement

Where Native placed different labels from the web, found by listing each engine's placed labels (`mbgl-render
--labels`; `map.queryRenderedFeatures()` on the web) over the same Parchment style and tiles: Lower Manhattan (z16,
pitch 60) and the Brooklyn Bridge (z16.5, pitch 60), without and with terrain, and Grandfather Mountain (36.1, -81.81,
z13, pitch 60). After these three changes the Grandfather Mountain labels match the web's exactly, with terrain and
without; Manhattan and Brooklyn share 34 to 63 of their 37 to 69 named labels with the web, the rest decided by
collisions between neighbours (below).

- **Sizes from the unevaluated `text-size`.** `SymbolLayout` evaluated `text-size` and `icon-size` through `layout`,
  which holds every zoom function already evaluated at the tile's zoom, so the anchor search measured labels with the
  tile zoom's size where GL JS uses the size at zoom 18 (`textMaxSize`), and laid them out at the tile zoom's size
  where GL JS uses zoom + 1. With Parchment's `River labels` (8 px at z12, 14 at z16, 20 at z22) a creek name measured
  9.5 px instead of 16: it fitted on short, curving stretches GL JS rejects, so Native drew 9 creek names at
  Grandfather Mountain to the web's 1, and road labels and one-way arrows moved too. `SymbolLayout::evaluateSize`
  evaluates the layer's unevaluated value (`textSize`, `iconSize`, kept with the global state) at zoom + 1 and zoom 18;
  the size at the tile's zoom, which goes to the shaders, is unchanged. Test: `label-placement/anchor-text-max-size`.
- **Perspective cut-off.** GL JS does not place a symbol whose perspective ratio (`0.5 + 0.5 × cameraToCenterDistance /
  w`) is under 0.6, more than 5 times the camera-to-centre distance away or behind the camera; Native placed it.
  `CollisionIndex::perspectiveRatioCutoff` applies it to boxes (`placeFeature`) and to line labels by their anchor
  (`placeLineFeature`). A label that may overlap is still shown, as in GL JS (`alwaysShowText`). With the default field
  of view the ground beyond GL JS's 85° horizon is sky before it is that far, so it shows at wide fields of view and
  in the viewport padding. GL JS's collision index is shared by both projections, so the globe takes the cut-off too.
  Test: `label-placement/perspective-cutoff` (60°, pitch 55).
- **Per-tile cover under terrain.** GL JS gives every tile its own zoom whenever terrain is on
  (`allowVariableZoom`); Native kept one zoom up to `tileLodPitchThreshold`, so its far field took finer tiles, with
  more minor roads, shields and labels (12 shields to the web's 2 at Grandfather Mountain). `TilePyramid` now covers
  vector, GeoJSON, annotation and custom-geometry sources with `TileLodMode::Adaptive` while terrain is on (and the
  map's mode is `Default`), but no finer than the nominal zoom: a tile finer than the drape it is drawn into draws its
  lines thicker (`terrain/center-clamped-to-ground` caught the outline). The finer zoom GL JS would cover there still
  decides the layout (`overscaledZoomPerTile`). Raster drapes and the DEM keep the nominal cover, and the globe its own
  per-tile cover ([Globe](#globe)).
- **DEM tiles for shallow symbol tiles.** A point symbol takes its height in the vertex shader from the DEM tile
  covering its tile or an ancestor (`RenderTerrain::getTerrainData`), and the DEM's cover is finer than the far
  vector tiles, which nothing had loaded: Seven Devils and Matney sank to sea level, under the ground. The DEM source
  now also requests, without drawing them, the tiles of the per-tile cover shallower than its nominal zoom and their
  parents (a DEM tile size under the vector sources'), a handful of tiles, while a vector or GeoJSON source draws a visible
  symbol layer (`TileParameters::loadShallowTiles`; not the annotations' point layer, always present) and on Mercator; GL JS's DEM follows the per-tile cover itself. Test: `label-placement/terrain-tile-zoom` (the Dead Sea DEM at pitch 70: red labels filtered to zoom 12 stop
  where the far tiles turn coarse, and the black ones stand on the ground out to the horizon).

- **Tile placement order.** GL JS places a source's tiles finest first, then by wrap, x and y ascending
  (`Style._updatePlacement` re-sorts `getRenderableIds(true)` with `overscaledZ` descending and
  `OverscaledTileID.isLessThan`); the cross-tile index takes the same order. Native placed them in its draw order
  (finest first, then by rotated y before x), so where two labels in different tiles collided the other one won.
  `RenderSymbolLayer::prepare` builds `placementData` in GL JS's order (`tilesInPlacementOrder`); the draw order
  (`getRenderTilesSortedByYPosition`) is unchanged. Test: `label-placement/tile-order` (two labels colliding at a
  four-tile corner: the south-west one wins). `text-variable-anchor-offset/pitched-offset` now matches GL JS's image
  exactly; `text-variable-anchor/pitched-rotated-debug` and `debug/collision-pitched-wrapped` (Native's own images)
  were re-rendered.
- **Line labels along their projected, offset path.** Ported GL JS's `placeGlyphAlongLine` (the walk follows the
  offset line: each vertex is shifted by the segment normal times `lineOffsetY` and joined to the next offset segment
  at their intersection, `findOffsetIntersectionPoint`, or at the shifted vertex where the line doubles back or the
  segments are parallel; synthetic vertices behind the camera are built from the distance walked so far and not
  cached) and `placeCollisionCircles` (`CollisionIndex::placeLineFeature`): the first and last glyph's walks give the
  label-plane path, pitched labels project it to the viewport (the longest unoccluded run; no circles if any point is
  behind the camera), it is clipped to the padded viewport, and circles of radius `circleDiameter / 2 × perspective
  ratio + text-padding` are laid every 2.5 radii, inset a quarter radius at both ends. The diameter is GL JS's
  `max(10, shaping height) × text size at zoom + 1 / 24` (`CollisionFeature::circleDiameter`, tile units). The label
  plane's font size is GL JS's: `size × pitchedTextCorrection / r` pitched with the map and `size × r` in the
  viewport, with `r = 0.5 + 0.5 × cameraToCenter / cameraToAnchor`; the glyphs are laid out with it too
  (`reprojectLineLabels`), where Native had used `0.5 + 0.5 × cameraToAnchor / cameraToCenter` the other way round,
  so pitched line labels spaced their glyphs up to 10% differently. The layout's circles (`feature.boxes`) are now
  only drawn by the collision debug view, which still shows them (`placeStaticLineCircles`). Tests:
  `label-placement/offset-line-collision` (two labels pushed toward each other collide; a curving offset label), and
  `text-keep-upright/line-placement-true-offset`, `-true-pitched`, `-true-roll-pitch-bearing` and
  `text-pitch-alignment/viewport-overzoomed` now match GL JS's images exactly. The query tests `symbol/inside`,
  `symbol/rotated-inside`, `symbol-features-in/tilted-outside` and `mapbox-gl-js#3534` take what GL JS 6.21 returns
  for the same query (checked in the web fork); `regressions/mapbox-gl-js#5911a` (ignored) and the other line-label
  images, Native's own, were re-rendered.
- **Variable tile zoom past the pitch without terrain.** GL JS varies the Mercator cover's zoom per tile without
  terrain once the pitch passes `clamp(78.5 − zfov / 2, 0, 60)`, `zfov` the vertical field of view widened by roll
  (`allowVariableZoom`). `TilePyramid` takes the `Adaptive` cover there for every source on Mercator, over the
  source's whole zoom range (no drape to keep it under the nominal zoom). A map that tunes its level of detail
  (`tileLodMinRadius`, `tileLodScale` or `tileLodPitchThreshold` off their defaults) keeps Native's own split.
  `text-pitch-alignment/viewport-line-folds-on-pitched-screen` now labels its straight line in both tiles it crosses,
  as the web does. Tests: `label-placement/pitch-tile-zoom` (the web's tile numbers, 18 near to 15 far, at pitch 66);
  `tile-lod/default` and `tile-lod/zoom-shift` re-rendered.

**Not ported.** `decks/bridge-labels` keeps its 0.3% allowance: the flat name under the bridge still sits at another
anchor along its road. It is not placement order, path collision or the clip (both clip by the anchor alone).

- The web fork's placement changes (labels placed less often while the camera moves, the placement interval floor,
  covering tiles shared between sources, symbol layers indexed by source) change when placement runs and how fast,
  not what it places in a still view, so they are left to the performance step (B8).

**The web references** (`/tmp/parchment-ref/render.mjs`) left GL JS's `zoomLevelsToOverscale` at its default (4),
where the web app sets it to `undefined` (`maplibre-strategy.ts`): the references covered the basemap past z14 with
child tiles the app never makes, which is why their `Pier 11 – …` ferry labels crossed the Brooklyn Bridge. They also
did not pass `isolatedCollisionLayers`, which the engine renders here need too (`mbgl-render --isolated "POI dots"`):
without it the POI dots crowd out building and road labels.

**Tools.** `mbgl-render --labels` prints each placed symbol's layer and name after rendering; `--collision` draws the
collision boxes; `--isolated <layer>` (repeatable) sets the isolated collision layers.
`scripts/parchment/render-web-reference.mjs` reads fixtures missing from `metrics/integration` (the glyphs) from
`cache-style.db`, as Native's runner does, takes the `maxPitch` test metadata, and `scripts/parchment/reference/camera.ts`
runs `setVerticalFieldOfView`.

**Tests.** `label-placement/{anchor-text-max-size, perspective-cutoff, terrain-tile-zoom}`, their `expected.png`
rendered by the web fork (`v6.20.0-transit.1-terrain.7`), and `label-placement/{tile-order, offset-line-collision,
pitch-tile-zoom}` (`v6.21.0-transit.1-terrain.1`), each failing before its change and passing after on the
macOS Metal runner. `map-mode/tile-avoid-edges` (tile mode, which GL JS does not have, its image Native's own) is
ignored: its Chicago style's road labels move with the zoom 18 size.

### Frame time

Profiled with `sample` on an optimized macOS Metal runner (RelWithDebInfo) over a Charlotte uptown path (z16 to 18,
pitch 60, bearing −30 to 30; terrain from Mapterhorn, shading, decks, landmarks and objects on the Charlotte style,
393 × 852 at pixel ratio 2, 367 frames, data from an app's tile cache). Over half the main thread went to
`CrossTileSymbolIndex::addLayer`: an overscaled tile with symbols off screen is registered again every frame, and
the viewport test read the terrain's height at every anchor, through a lat/lng round trip and a projection per zoom
level. Three changes, none visible (the render suite is unchanged):

- `TerrainElevationIndex` projects a location once, at zoom 0, and scales it by 2^z for each level and mesh level;
  projecting at zoom z is exactly that, so the answers are bit for bit the same.
- The bucket keeps its anchors' heights (`SymbolBucket::anchorElevations`) with the terrain state they were read in
  (`RenderTerrain::elevationKey`: the height copy, the exaggeration and each loaded DEM tile's data and revisions),
  and reads them again only when that changes.
- `bearingOf` reads a number directly instead of formatting it as text and parsing it back (a line object's
  heading), which reads back the same number.

Main-thread CPU for the path fell from 60.5 s to 38–41 s (165 to about 107 ms a frame, static renders, which place
labels every frame). What is left is the objects' gather (`runPlanted`, `buildExclusions`, rebuilt each gather) and
Metal uploads. Per frame, averaged with loading: 447 draw calls, 351 buffer updates (424 KB), 70 uniform updates.

Turning each feature off on the same path (61 frames, main-thread CPU, a loaded machine so ±10%): all on 6.6 s,
terrain off 3.2 s, every 3D layer off (shading, objects, landmarks, decks; terrain kept) 4.4 s, objects off 5.7 s,
landmarks off 6.3 s, shading or decks off no measurable change. Terrain is the largest share: label placement under
it, the drape's render-to-texture passes and the per-tile cover. GPU time is not measured here (the headless
runner waits on it in `swap` for under 4% of the main thread at 393 × 852 @2x).

**Steady frames on OpenGL ES** (`terrain.32`). On the Pixel the render thread made about a thousand vertex array
objects and five hundred buffers a frame while panning, which Metal, having no vertex arrays, never showed. Three
causes:

- The objects and landmarks keyed their placement on the terrain's height index, which is a new object whenever the
  drawn mesh tiles change, so nearly every frame of a pan over terrain gathered the planting again and built every
  object, cast and landmark drawable anew. The objects now gather again only when the tiles or the view move on
  (`gatheredKey`); new ground stands the same gather on it (`place(…, regather = false)`). Each model keeps its
  drawables between arrangements (`RenderObjectLayer::ModelDraw`): its instances are written into the same vertex
  vector and only its instance count is set again when it changes (`resize`); a model leaving the view drops its
  drawables, a new one builds them. The lamps' pools and glows are refilled in place (`light_pools::refill`). The
  landmarks build their drawables again only when what they hold changes (each landmark's model and doors, the glass
  order), since where each stands reaches the shaders through uniforms every frame.
- `DrawableGL::upload` made a new vertex array whenever a segment's index buffer changed, and
  `updateVertexAttributes` (raster, hillshade and colour relief, every frame) threw away each segment's array. A
  segment now keeps its array and binds it again when the bindings were rebuilt or the index buffer replaced
  (`VertexArray::bind` sends only what changed, and turns off attributes the new bindings lack). This also fixes an
  array kept bound to the old buffer after an instance vector outgrew it.
- `RenderingStats::numVertexArraysCreated` counts them. `SteadyFrames` (`test/renderer/idle_frames.test.cpp`) redraws
  six scenes and nudges the camera a pixel, expecting no new vertex arrays and, on OpenGL, no new buffers; and
  changes the terrain's exaggeration, which gives the objects and landmarks new ground, expecting no new vertex
  arrays. Metal takes uniform buffers from its pool, so the buffer count is checked on OpenGL only.

On the Charlotte path (`scripts/parchment/frame-path.mjs`, 120 still frames on ANGLE) vertex arrays made fell from
600 to 150 a frame; what is left is symbol drawables for tiles new to each still frame.

**OpenGL ES on the Mac.** macOS's own OpenGL stops at 4.1 and cannot compile `#version 300 es`, so the GL runners
build against ANGLE instead (`-DMLN_MACOS_ANGLE_DIR=<dir>` with `include/` holding the Khronos EGL and GLES headers and
`lib/` a `libEGL.dylib` and `libGLESv2.dylib`, taken from any Chromium-based app, their install names set to their
own paths with `install_name_tool -id` and signed again with `codesign -f -s -`). It runs the Linux EGL backend.

```sh
cmake -B build-macos-gl -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DMLN_WITH_OPENGL=ON -DMLN_WITH_METAL=OFF \
      -DMLN_WITH_GLFW=OFF -DMLN_MACOS_ANGLE_DIR=/path/to/angle
build-macos-gl/mbgl-render-test-runner --manifestPath metrics/macos-angle-style.json
```

`metrics/macos-angle-style.json` compares with Metal's images and ignores what only rasterises differently on GL
(`ignores/platform-macos-angle.json`: debug overlay lines drawn 1 px wide, edge and glyph anti-aliasing, the globe's
seams). With it, every fork feature (shading and `fill-extrusion-roof-color`, objects, landmarks, decks, occlusion,
terrain, line elevation) matches Metal's images on GL ES. `scripts/parchment/frame-path.mjs` writes a render test that
flies a camera path over an app scene (style, controls, shading and model pack) for profiling either backend.

**A pan over overscaled tiles** (`terrain.33`). Past a source's last zoom (z15 and up on the basemap) every symbol
bucket is overscaled, and `CrossTileSymbolLayerIndex::addBucket` leaves its off-screen symbols out
(`hasUninitializedSymbols`). Upstream then indexed such a bucket afresh on every frame: freed its IDs, matched every
symbol against the parent and child tiles and built a new `TileLayerIndex`, for every symbol layer and tile, which on the
Pixel was most of the render thread at z15 to z19. The bucket now keeps the symbols it had in view when it was indexed
(`SymbolBucket::indexedInView`) and is indexed again only when that set changes; the IDs are those a fresh index would
give it. Test: `CrossTileSymbolLayerIndex.anOverscaledBucketIsIndexedAgainOnlyWhenWhatIsInViewChanges`.

Testing every anchor against the viewport still cost a projection per symbol per frame. The test keeps a whole viewport
of margin on each side, so an overscaled bucket is now tested again only once the view has moved a quarter of the
viewport, or the zoom by 0.1, the bearing or pitch by 3°, or the terrain's heights have changed (`SymbolIndexView`,
`terrain.35`). The terrain's height samplers are made once per tile for all symbol layers and kept while the heights
stay (`CrossTileSymbolIndex::prepare`, `elevationOf`); each was a scan of the loaded DEM tiles per layer per tile per
frame.

**Symbol drawables while panning** (`terrain.35`). `RenderSymbolLayer::update` set every symbol drawable's attributes
again on every frame (upstream's "TODO: detect whether anything has actually changed"), allocating new attribute objects
that, on OpenGL, rebuilt each drawable's bindings every frame. The attributes share the bucket's vectors, which
placement changes in place, so they are set again only when the bucket or the evaluated layer properties are another
(`SymbolDrawableData::attributesBucket`, `attributesProperties`). A layer with `symbol-sort-key` inserted each of its
sort-key ranges into a sorted list, a walk of the list each; it is now sorted once (`std::list::sort` is stable, so
equal keys keep their tile order, as the insertions did). A Metal drawable moves its attribute time mark only when it
rebuilt its attributes, rather than reading the clock on every upload. (On OpenGL the same change lost the decks' and
tunnels' sun shadows in the ANGLE run, so there the mark still moves on every upload.)

**A camera moving every frame** (`terrain.39`). Guidance's following camera moves every frame, and on the emulator vertex
arrays made climbed from 15k to 67k over a drive. On ANGLE, `mbgl-pan --camera follow` (a jump every frame round a
600 m loop, turning to face its way) made 8.7 a frame; now 4.6, what is left being drawables for tiles coming into view.
- The landmarks built every landmark's drawables again whenever one entered or left the view (about 150 shadow casts
  each time). Each landmark now keeps its drawables while it is drawn with the same model (`DrawItem::key`: id, model,
  door count); `build(context, full)` drops those that left and builds those that arrived, and a change of options,
  flavour or an evicted model still builds them all. A change in the glass's farthest-first order re-ranks the glass
  drawables' priorities in place (`rankGlass`) rather than building anything.
- An object model gone from the arrangement (a near model swapping with its far variant as the camera moves) keeps its
  drawables switched off (`ModelDraw::idleSince`), its casts below every shadow map's height; the 24 most recently idle
  are kept, each for at most 10 s.
- A terrain tile whose drape target the pool replaced takes the new texture in place instead of being built again, and
  OpenGL's one instanced depth drawable takes new instance indices when the tile set changes instead of being remade.
- `mbgl-pan --camera follow|fly` drives the camera, and prints the vertex arrays made a frame and per 1,000 frames;
  `--plan`, `--padding-bottom`, `--pad-late`, `--resize-late` and `--still <png>` render a settled frame for viewport
  checks. Tests: `SteadyFrames.AMovingCameraRebuildsNothing` (two laps of a small loop after a first: at most 8 vertex
  arrays, for terrain tiles crossing the view's edge; 26 to 724 before), `ViewportChanges.*` (new padding or size draws
  as a map that started with it).

**Style changes that leave the layers alone** (`terrain.39`). Every style change sent the decks, tunnels, objects and
landmarks controllers through every layer, copying ids; during guidance the route gradient's paint (about 12 a second)
and GeoJSON updates kept Android's main thread busy in that walk. `Style::Impl::getStructureRevision` counts only what
the controllers read (sources and layers held, their order, sources, source layers, filters, zoom range, visibility,
metadata and muting, the terrain); source data, paint and images move `getRevision` alone
(`Layer::Impl::hasStructureDifference`), and the controllers sync on the structure revision. A deck route, its colours
or the metres travelled update only the deck layer (one lookup). A GeoJSON source skips data identical to what it holds:
`GeoJSONData::create` keeps a 64-bit hash of the GeoJSON (`util::hashGeoJSON`: geometry, ids and properties in any
order), and `setGeoJSONData` returns early when it matches, so neither an update nor a relayout follows. Android's
asynchronous GeoJSON conversion now answers a failed conversion, so the updates queued behind it still run. Test:
`Map.DataAndPaintChangesLeaveTheControllersAlone`.

**Object casts and uploads** (`terrain.38`). A layer group's upload skips disabled drawables, and the objects' shadow
casts are enabled by height (`tallest >= least`) in `drawCast`, after the upload. A cast left disabled in one frame
missed the upload in which another drawable of its model outgrew their shared instance vector, which frees the old GPU
buffer; enabled again, it bound the freed buffer (iOS crashed in `BufferResource::bindVertex` under
`RenderObjectLayer::drawCast` with building shadows on and the camera moving; on OpenGL ES it drew from a deleted
buffer). `RenderObjectLayer::uploadCasts` now enables every cast before uploading, and `drawCast` still picks which
draw. Rule for any layer: a drawable enabled after the upload pass must have been uploaded in it. Test:
`ShadowCasts.ZoomingOverObjectsDrawsEachCastFromALiveBuffer` (crashed on Metal under `MallocScribble` before).
Since `terrain.43` the casts are uploaded only in a frame after an arrangement (`castsChanged`), the only place their
shared instances are written or casts added; in other frames no buffer can have been replaced under them. A steady
Charlotte z17 pan spent 2.4% of the render thread uploading casts that had not changed; now 1.0%.

**Attributes read from uniforms on Metal** (`terrain.40`). A shader attribute whose value comes from a uniform (a
constant paint property, or an extrusion cast's ground with no terrain) still has a vertex descriptor entry, and Metal
needs a buffer bound at its index; upstream bound nothing, so the draw read whatever buffer an earlier draw had left
there, and under API validation "Buildings 3D/cast" (index 9, the ground) and the extrusions' paint indices 10 and 11
were reported unbound in each shadow pass, which starts a fresh encoder (about 6,300 errors over the cast scenes).
`mtl::Drawable::bindAttributes` now binds the context's empty vertex buffer at the index of every binding without a
buffer, before the real buffers, so a shared index keeps its real one. `RenderingStats::numUnboundVertexReads` counts
draws that still read an index with nothing bound (Metal only). Test: `ShadowCasts.*` expects none (1,158 to 1,368 per
scene before).

**Faded-out symbols** (`terrain.37`). A symbol drawable covers a run of a tile's symbols (one sort key, one segment
set), and at z17 most POI drawables hold only symbols that placement hid. Each drawable now keeps the range of opacity
entries its segments draw (`SymbolDrawableData::opacityBegin`/`opacityEnd`: vertices, or instances when instanced), and
after each placement that wrote the bucket's opacities (`SymbolBucket::opacityRevision`) it is enabled only if one entry
in that range is non-zero. A packed opacity holds the current and the target opacity, so a symbol fading in or out still
draws; the skip is pixel-identical (the render suite is unchanged). The symbol tweaker leaves disabled drawables alone.
Charlotte z17 pan on ANGLE: POI draws 1,324 to 135 a frame, GPU 7.4 to 4.0 ms, render CPU 112 to 13 ms; on Metal render
CPU 12.6 to 9.0 ms. Test: `HiddenSymbols.OnlyDrawablesWithASymbolShowingAreDrawn` (six labels at one point, one placed:
two draws, its halo and fill).

**Allocations per frame** (`terrain.37`). `test/src/mln/test/allocation_counter.cpp` replaces `operator new` in the test
runner and `mbgl-pan` and counts each thread's allocations (`test::threadAllocations`). `mbgl-pan` prints the map
thread's allocations a frame, and `--allocation-samples <file>` writes the stack of every 97th as collapsed stacks for a
flame graph. Smaller cuts in the same release: the DEM tile under a point is found without building a list of the loaded
tiles, the terrain cover's covered tiles are a sorted vector, the objects' exclusions are one sorted cell index instead of
a vector per cell, an object feature's lines and tile pieces are read once per feature cache, and the landmarks report
their replaced buildings only when the placements, what they contain or the models parsed change.

**The camera update on the UI thread** (`terrain.33`). `Map::Impl::onUpdate` runs on every camera change, and the
decks, tunnels, objects and landmarks controllers each scanned the style there (`Style::getLayer` is a linear search,
which also copied each id it compared). `Style::Impl` now counts its changes (`getRevision`, bumped with every update it
sends) and each controller skips a sync that finds the style at the revision it last left it at, or until its own
options change. The collection compares ids without copying them. Test: `Map.CameraUpdatesLookUpNoLayers` (twenty
`moveBy`s look up no layer, using `Style::Impl::getLayerLookups`, and a layer added afterwards is still muted under the
tunnels).

**The objects' gather while panning** (`terrain.33`). The gather runs again whenever the view moves a tenth of its span.
It read every feature of the drawn tiles again each time and built the ways, buildings and water to keep clear of
(`buildExclusions`) anew. The features read are now kept per set of drawn tiles (`objects::FeatureCache`, held by the
layer and handed to the gather in `Gather::cache`) and the exclusions with them (`GatherMemory::open`/`built`, keyed by
the same tiles), so a gather over the same tiles plants without reading or indexing anything again.

**The objects' gather over new tiles and new ground** (`terrain.41`). At z17 a pan brings a new overscaled tile into
view every few frames, and each new tile set made a new feature cache, so every drawn tile's features were read and
their geometry converted again, and the exclusions built from them anew; under terrain each change of the drawn mesh
tiles also ran `place` again, copying every placement. Now a new `objects::FeatureCache` takes the features of each tile
still drawn from the last one (`FeatureCache::previous`; a tile is the same when its data, id and zoom are), with the
lines, pieces and polygons they have read (`SourceFeature::polygons` is read once, like `lines`); the exclusions point
into those polygons instead of copying them; and new ground alone stands the objects already placed again
(`RenderObjectLayer::restand`, falling back to `place` if a plant would now come too close to a deck). Charlotte z17
pan on Metal (terrain, 400 frames): map-thread allocations a frame 14.0k to 9.4k mean (p90 23.3k to 20.0k), the
objects' gather 36% of them to 12%. The render suite is unchanged. Test:
`ObjectGather.TilesStillDrawnKeepTheirFeaturesAcrossCaches`.

In a continuous map the gather now runs on a worker (`terrain.42`, `RenderObjectLayer::gatherInBackground`): the
render thread hands it the drawn tiles, the view, the feature cache and the `GatherMemory`, keeps drawing the last
gather's objects, and places and arranges again when it answers (a new tile's own placements wait for it too). A gather
asked for while one runs is run after it, and its answer placed at once. Still images and snapshots gather on the render
thread, unchanged. Same Charlotte pan: map-thread allocations 9.4k to 7.75k a frame (p90 20.0k to 18.4k); render time
p90 about 15 to 12 ms on a loaded machine; with the landmarks' building keys kept per tile (see [3D landmarks](#3d-landmarks)),
7.5k (p90 16.7k).

**Where a steady pan's frame goes** (`terrain.42`, Charlotte z17 pitch 60 with terrain, Metal, `sample` over 10 s of
`mbgl-pan`, share of the render thread): waiting on the GPU in the headless swap 46%; encoding draws
(`LayerGroup::render`, `TileLayerGroup::render`) 18%; `createRenderTree` 10% (cross-tile index 2.8, vector source
update 2.1, symbol prepare 1.4, placement 0.8); uploads 7% (of which `RenderObjectLayer::uploadCasts`, which uploads
every cast every frame since `terrain.38`, 2.4); tweakers 5% (the symbol tweaker 4.8, two thirds of it
`mtl::BufferResource::update`); the landmarks 5.7% (their gather on new ground 3.1, `findContained` 1.6); the objects
3.3%. Next targets, in order: Metal makes a new `MTLBuffer` (`newBufferWithBytes`) for every update of a uniform array
over 4 KB, because it cannot tell when the GPU is done with the old one, about 3% of the frame; a ring of retired
buffers reused once the frame that last bound them has completed would remove it, but needs a completion handler on
every command buffer that draws (the view's, each offscreen target's, the headless backend's). The landmarks could
stand on new ground without gathering again, as the objects now do. Draw encoding falls only with fewer draws.

**OpenGL ES & cross-platform render-thread hotpaths** (`terrain.43`). `TileLayerGroup` and `LayerGroup` replace their
`std::set` drawable containers with lazily-sorted contiguous `std::vector`s, allocate `drawablesFailed` only on
exception, and track `num3DDrawables` so `TileLayerGroupGL::render` and `mtl::TileLayerGroup::render` skip the 3D
stencil pre-scan on 2D layers. `DrawableGL::draw` defers `glBindVertexArray(0)` from per-drawable to once per layer
group (and globe clip-mask pass); `DrawableGL::upload` skips segment re-binding and `MonotonicTimer::now()` when
bindings and index buffer serial are unchanged; `VertexAttributeArray::isModifiedAfter` scans only populated attribute
bits via a `populatedMask`. `RenderSymbolLayer::update` caches per-tile sync state (skipping `removeDrawablesIf`,
`updateTile` and `skipHiddenSymbols` when unchanged) and allocates `collisionBuilder` lazily; `hideGlyphs` bulk-appends
via `VertexVector::extend`; `SymbolLayerTweaker::execute` caches per-tile projection, terrain and `SymbolDrawableUBO`
data (sharing `UniformBufferPtr`s across sorted drawables of the same tile and caching up to 8 `SymbolTilePropsUBO`
slots). `RenderFillExtrusionLayer::updateGround` samples `TerrainElevationIndex::WorldSampler` directly in Mercator
world space with a single-tile cache (removing per-building `atan`/`sinh`/`log`/`tan` and hash lookups), and
`TerrainElevationIndex::Grid` decodes `DEMData` rows directly from the image buffer. `ImageManager::imageUpdateRevision`
lets `GeometryTileRenderData::prepare` skip `updateImages` in O(1) when no image was updated. `gl::Context` shares
size-keyed `DepthStencil` renderbuffers via `weak_ptr` across sequential drape `OffscreenTexture` bakes.
`gl::BufferAllocator` stages UBO writes into a single 64 KB CPU staging buffer flushed via one `glBufferSubData` on
`UniformBufferArrayGL::bind()` or page rollover (removing per-UBO `glMapBufferRange`/`glUnmapBuffer` round-trips), while
`UniformBufferArray` tracks a `populatedMask` bitmask. `RenderSymbolLayer::update` coalesces consecutive
same-tile/bucket/type sorted segments into a single drawable and merges contiguous index ranges without altering draw
order; `Placement::updateBucketDynamicAttributeData` pre-reserves and bulk-appends via `VertexVector::extend`;
`RenderObjectLayer::arrange` avoids per-object `farSuffix` string allocations and selects budgeted instances via
`std::nth_element`; `RenderLandmarkLayer` keys `tileJudgements` by a flat `{sourceLayerIndex, CanonicalTileID, data}`
struct in dense hash maps and skips rescanning building tiles when all hidden keys remain candidates.

**Zoom smoothness: symbol segment batching, landmark zoom thresholds, off-thread tile teardown and drape pacing** (`terrain.43`).
`SymbolLayout::addSymbol` now shares a single `vertexOffset` across `symbol-sort-key` segments within each 65k-vertex
chunk (computing relative `uint16_t` indices and returning the buffer-global `startIndex`), and `RenderSymbolLayer::update`
batches non-overlapping sorted symbol layers (`icon/text-allow-overlap` and `icon/text-ignore-placement` undefined or
constant false) into a single coalesced drawable/VAO per tile and keys its `syncedTiles`/`updateExisting` check on a
`paintConstantMask` instead of the per-frame `LayerProperties` pointer. `TileLayerGroup` replaces its
`std::unordered_multimap` with `mln::unordered_map<TileLayerGroupTileKey, std::vector<gfx::UniqueDrawable>>` (removing
$O(N^2)$ hash-chain insertion/removal). `RenderLandmarkLayer` tracks exact `[gatherZoomLow, gatherZoomHigh)` thresholds
instead of re-gathering every 0.05 zoom steps, reuses unchanged `Placement`s, and only increments `version` when `shown`
actually changes (eliminating per-frame `RenderShading` shadow/AO rebakes during zoom); `RenderFillExtrusionLayer::castKey`
quantizes zoom-growing heights to 0.1-zoom steps. `SymbolBucket`'s constructor takes non-const `&&` so `symbolInstances`
and `sortKeyRanges` move instead of copying on worker threads. `GeometryTile::~GeometryTile` releases `featureIndex` and
atlases immediately and offloads uniquely-owned `SymbolBucket` CPU vectors to the worker pool rather than freeing them on
the render thread, and `GeometryTileWorker::~GeometryTileWorker` drops its redundant render-thread hop.
`CrossTileSymbolIndex` switches to dense hash containers and asymmetric `SymbolIndexView::closeTo` zoom margins
(`+1.0` zoom in, `-0.35` zoom out). `DeckLabelRaiser::update` retains cached per-tile `RaisedLabels` whose overlapping
deck boxes and exaggeration did not change. `RenderTarget::renderDrapedLayerGroups` skips draped layer groups with no
overlapping drawables for the active pass, `TileLayerGroupGL::render` skips `renderTileClippingMasks` when no enabled
drawable needs stencil, and `TerrainLoadMode::Balanced` tightens its budget to 12 new-tile builds and 4 drape re-renders
per frame (keeping full `meshTargetZoom = 22` and 48 mesh tiles).

**Zero-opacity bucket skipping, landmark containment/fill caching and Metal per-frame autorelease pool** (`terrain.43`).
Constant-zero-opacity `line`, `fill` and `circle` layers (no zoom dependency on opacity and no active transition, e.g.
`Building roof edge` outside plan view and `Keep *` source-keepalive layers) set `LayerProperties::skipBucketGeometry`;
`PatternLayout::createBucket` and `GeometryTileWorker::parse` still index their features in `FeatureIndex` (keeping
`queryRenderedFeatures` intact) while skipping bucket allocation and tessellation, and `RenderOrchestrator` relayouts
the source if `skipBucketGeometry` flips. `PaintPropertyBinders::release` shrinks retained feature-state vertex vectors
to fit. `RenderLandmarkLayer::findContained` now evaluates verdicts only for the small candidate set of buildings inside
at least one landmark using dense `std::string_view` hash maps instead of inserting every building feature in drawn
tiles into a `std::map`, and `RenderLandmarkLayer::fill` caches `fillsChecked` so landmarks needing no ground fill do
not re-run `terrain::groundFill` on subsequent gathers or restands. `mtl::CommandEncoder` wraps each frame in an
`NS::AutoreleasePool` so temporary `MTLCommandBuffer`s and evicted textures drain every frame even outside UIKit run
loops. NYC Midtown z16.5 pitch 65 on Metal (1200 frames): render ms mean 5.49 ms, p99 20.1 to 16.4 ms, map-thread
allocations 6.7k to 5.7k (400-frame run: 7.6k to 6.1k, peak memory 1.05 GB to 951 MB).

**OpenGL ES UBO allocator defragmentation and pooling** (`terrain.43`). `gl::BufferAllocator` previously tracked
unaligned byte sizes in `occupancyBytes` while aligning offsets to `GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT` (256 B on
modern mobile GPUs), so a 100%-full 8 KB page of small UBOs still fell below the 10% fragmentation threshold and
`defragment()` pushed newly filled pages onto the same `inFlightBuffers` list it was iterating, self-feeding until the
free and reclaimed pools were exhausted. It also ran only every 5th frame (`defragFreq = 4`), capped `freeList` at 48
8 KB pages (deleting and recreating hundreds of GL buffers every 5 frames), and issued one `glMapBufferRange`/`glUnmapBuffer`
pair per relocated UBO. `BufferAllocator` now tracks aligned occupancy, fixes `Buffer::align`, uses 64 KB pages with a
128-page free pool, recycles GPU-completed and empty pages every frame in `gl::Context::beginFrame()`, snapshots
`inFlightBuffers` before relocating (capped at 8 fragmented pages per frame), and batches relocated UBO copies into one
map/unmap per destination page. NYC Midtown z16.5 pitch 65 on ANGLE (600 frames): render ms mean 54.2 to 5.79 ms, p90
191.2 to 8.24 ms, p99 415.2 to 22.48 ms, p90 map-thread allocations 80.5k to 7.8k, peak memory 2.00 to 1.66 GB.
Charlotte z17 terrain pan on ANGLE: render ms mean 8.73 to 5.45 ms, p99 26.72 to 11.30 ms.

**Natural gesture smoothness: location-puck dedupe, per-source image relayout, circle pass fix, LRU tile drawables, worker DEM grids and binder trim** (`terrain.44`).
Profiled on a Pixel 8 Pro replaying a recorded 45.65 s real-finger NYC Brooklyn Bridge / Downtown Brooklyn / Prospect Park 3D camera trace (`z11.8..18.1`, `pitch 0..36°`, dark Cupertino + HD roads + terrain + 3D buildings/objects/landmarks/decks + Transit) with `simpleperf`:
- **Per-source `hasImageDiff` & one-way `skipBucketGeometry` relayout (`ImageManager`, `RenderOrchestrator`)**: `ImageRequestor::requestorSourceID()` (overridden by `GeometryTile`) and `ImageManager::collectSourcesRequesting(id, outSources)` scope image-removal and image-resize/SDF-change relayouts strictly to sources whose tiles actually reference the affected image (falling back to global relayout only for sourceless requestors), so `onRemoveUnusedStyleImages` evictions and location-puck/transit icon updates never re-parse unrelated vector sources (`detail`, `openmaptiles`). `RenderOrchestrator` also only inserts into `constantsMaskChanged` when `skipBucketGeometry` transitions `true → false` (never `false → true`).
- **`RenderCircleLayer::evaluate` independent fill/stroke pass check**: separates `hasFill` (`radius > 0 && color.a > 0 && opacity > 0`) and `hasStroke` (`strokeWidth > 0 && strokeColor.a > 0 && strokeOpacity > 0`) instead of OR-combining them across properties. Invisible source-keepalive circle layers (`circle-opacity: 0`, `circle-radius: 1`, `circle-stroke-width: 0` with a zoom-ramped `circle-stroke-opacity`) previously flipped `passes` and `skipBucketGeometry` on every z12/z14 zoom crossing, triggering full `detail`/`landmarks` source relayout storms.
- **Worker-built & cached `TerrainElevationIndex::Grid` (`HillshadeBucket`, `RasterDEMTileWorker`, `RenderTerrain`)**: `HillshadeBucket::getElevationGrid()` caches its `std::shared_ptr<const TerrainElevationIndex::Grid>` keyed by `(borderRevision, contentRevision)` and pre-builds it on `RasterDEMTileWorker::parse` after carving; neighbor `backfillBorder` updates copy `heights` and decode only the 4 border edges via `Grid::withUpdatedBorders` (128× fewer pixel decodes on `512×512` DEM tiles). `RasterDEMTileWorker` also caches its decoded/upsampled base `PremultipliedImage` keyed by `(data, encoding, id, fineFrom)` so deck/tunnel re-carving skips `decodeImage` + `upsample`, and `decks::bedTile` precomputes `PreparedBed` bounds for fast AABB rejection.
- **Feature-state-only `PaintPropertyBinder::featureMap`**: `SourceFunctionPaintPropertyBinder` and `CompositeFunctionPaintPropertyBinder` cache `hasFeatureState = detail::usesFeatureState(...)`, skip populating `featureMap` and short-circuit `updateVertexVectors` when false, and store `FeatureVertexRangeMap` in `mln::unordered_map` instead of `std::map` (cutting both worker `FillExtrusionBucket::addFeature` allocations and RenderThread bucket teardown).
- **LRU off-screen tile drawable retention (`RenderLayer`, `Drawable::clearRenderTile`, `LayerTweaker`, `TilePyramid`)**: `RenderLayer::pruneOrRetainDrawables` retains up to `maxRetainedOffscreenTiles = 20` recently off-screen tiles' disabled drawables (with cleared `renderTile` so tiles do not leak `LayoutResult`s; `LayerTweaker::checkTweakDrawable` skips disabled drawables) across `RenderFillLayer`, `RenderLineLayer`, `RenderFillExtrusionLayer` (+ `castGroups`), `RenderCircleLayer` and `RenderSymbolLayer`, with `TilePyramid`'s `conservativeCacheSize` floored at `20` and `panTiles` prefetch skipped while `isScaling()`.
- **Deck, object, shading, landmark, building, terrain and symbol gesture pacing**: `RenderDeckLayer` uses persistent `unordered_map` drawable/cast ownership, precomputed `TileEntry::pieceIDs` + 64-bit `shownHash` + `Part::perUnit` transforms, 400 ms camera-motion cooldown on `carve()`, and defers `rebuildSurfaces()` while moving; `RenderObjectLayer` adds a 400 ms motion cooldown and `movingGatherInterval = 1.0 s`; `RenderShading` couples `occlusion` and `lights` into a single overhead bake (`movingOverheadInterval = 250 ms` with a `0.4×half` coverage guard so receivers sharing `occlusionMatrix()` never desync or flicker lamp lights) and paces `sun` (`500 ms`) on a separate frame; `RenderFillExtrusionLayer` uses `ColorMode::unblended()` when `opacity >= 1 && !hasPattern` for tiled-GPU HSR/FPK and caps `updateGround()` to 2 initial / 1 refresh tile per frame while moving; `RenderLandmarkLayer` paces mid-gesture gather/restand (`350 ms`), caps `uploadModels` to 1/frame while moving, and defers `findContained()`; `RenderTerrain` caps existing-DEM texture refreshes to 1/frame while moving; `DeckLabelRaiser` runs asynchronously on `threadPool`; `Placement` skips `terrain->elevationSampler()` for point symbols and detaches `prevPlacement` off-thread; `GeometryTile::~GeometryTile` keeps GPU `VertexVectorBase::buffer` teardown on the render thread and offloads CPU `featureIndex` + uniquely-owned `SymbolBucket` vectors to `threadPool`; `Coercion::toNumber` uses exception-free `std::strtof`; Android `SymbolLocationLayerRenderer` skips `accuracyAlpha <= 0` updates and deduplicates sub-threshold puck updates.
- **OpenGL ES per-draw & dynamic-buffer hot path (`Texture2D`, `Texture2DArray`, `UploadPass`, `DrawableGL`)**: `DrawableGL::bindTextures()` calls `bindToUnit()` without redundant per-draw `glUniform1i` (every sampler uniform is bound once to its fixed slot in `ShaderProgramGL::reflectProgram`); `UploadPass::getBuffer()` orphans updated shared VBOs via `glBufferData(..., GL_DYNAMIC_DRAW)` (even when passed `StaticDraw`, eliminating Mali pipeline stalls on dynamic symbol/opacity/ground uploads); `DrawableGL::upload()` skips re-binding segment VAOs when rebuilt attribute bindings reference the same GL buffers and layout in place.
- **Zoom-adaptive 3D terrain drape resolution (`RenderTerrain::drapeSizesFor`, `fullSizeDrapeTilesOf`, `Renderer::Impl`)**: Scales `1024×1024` vs `512×512` drape targets by zoom instead of locking every non-finest tile or moving gesture tile to `512 px`. At street zooms (`z ≥ 13.5`), leftover full-size slots (up to `nearest`) promote midground `finestZoom - 1` tiles so the center of a tilted view stays sharp alongside foreground `finestZoom` tiles; at `z ≥ 11`, new tiles bake at full `1024 px` immediately rather than deferring to `512 px` during gestures (avoiding both blurry pop-in and double-baking); at `z 9..11`, full-size quota halves (`8/12` on High) with gesture deferral; below `z 9`, all targets use `512 px`.
- **C¹-continuous bilinear terrain relief & street-zoom relief softening (`terrain.vertex.glsl`, `gl/terrain.hpp`, `mtl/terrain.hpp`, `TerrainLayerTweaker`)**: Replaced `dem_pair()`'s diagonal `mix(dem(c), dem(c + (1,1)), 0.5 * (f.x + f.y))` approximation (which jumped discontinuously across every DEM texel boundary, producing diagonal saw-tooth facets at close zooms) with an exact C¹-continuous 2-texel bilinear central difference reusing the 4 elevation texels plus 8 shared border texels (`12` VTFs total, zero extra fetches) over `span_units = 2.0 / max(coords.x * w, 1e-6)`. `TerrainLayerTweaker` also eases `relief_strength` to `0.35×` across `z 15.5..17.5` and both GLSL and MSL clamp relief highlights to `1.35×` so carved highway/bridge embankments no longer blow out white.
- **Seamless Android frame pacing (`MapRenderer.java`)**: `setMaximumFps` propagates the cap to `Surface.setFrameRate(..., FRAME_RATE_COMPATIBILITY_DEFAULT, CHANGE_FRAME_RATE_ONLY_IF_SEAMLESS)` on API 30+/31+ so LTPO displays sync cleanly to 60/30 Hz, and `holdForMaximumFps()` applies a `2 ms` vsync grace margin so 60 Hz ticks do not defer past their own deadline.
- **Pixel 8 Pro 45.65 s Brooklyn 3D terrain replay**:
  - 60 Hz touchless cap (Pass 3 baseline → Pass 8): mean `41.0 → 50.2 fps`, median `42.0 → 51.0 fps`, p10 `25 → 45 fps` (+80%), min `18 → 32 fps`, `<30 fps` `11 s → 0 s`, `<40 fps` `20 s → 2 s`, total VAOs `32,490 → 14,712` (-55%).
  - Uncapped frame-duration headroom with 3D terrain enabled (Pass 8 → Pass 12): mean `74.8 → 80.0 fps`, median `72.0 → 84.0 fps` (+12 fps), CPU p50 `9.70 → 8.95 ms` (`21/44 s ≤ 8.33 ms`), GPU p50 `9.39 → 8.58 ms` (`19/41 s ≤ 8.33 ms`), `Targets` p90 `1.23 → 0.98 ms`, `Opaque` p50/p90 `2.29/4.97 → 1.82/3.82 ms`, `dtMs` p95 median `30.8 → 26.1 ms`, zero lamp/surface flickering.
  - 60 fps thermal-capped production config with 3D terrain enabled (Pass 13): mean `54.0 fps`, median `55.0 fps`, p10 `45 fps` (vs `37` uncapped), min `36 fps` (vs `23` uncapped, `+57%`), `<30 fps` `0 s` (vs `4 s`), `dtMs p95` p90 `40.1 ms` (vs `64.6 ms`, `-38%`), `BIG` die `68°C` (vs `91°C`, `-23°C`), `G3D` die `67°C` (vs `79°C`, `-12°C`), `VIRTUAL-SKIN` `38.48°C` (`Thermal Status: 0`, vs `39.5°C` / `Thermal Status: 1` uncapped). Porting note: all core & shader changes live in shared `src/mln/` and `include/mln/shaders/{gl,mtl}/` and ship to both Android GLES and iOS Metal (`MapLibre.xcframework`).


**Orchestrator renderability, cross-tile elevation key caching and per-location restand keys** (`terrain.43`).
`RenderOrchestrator::createRenderTree` now updates `markLayerRenderable` once after all sources have populated
`updateList` (previously it ran inside the source loop, toggling every later source's layers off and back on every
frame) and stores `layerRenderItems` in a sorted `std::vector` instead of a per-frame `std::set`; `updateLayers` no
longer pre-reserves empty `changes` and `allFeatures` containers. `CrossTileSymbolIndex` caches
`RenderTerrain::elevationKeyForTile` per unique tile each frame so `deepestDEMTileOver` runs once per tile rather than
once per symbol layer. `TerrainElevationIndex` adds `elevationKeyAt` and `elevationKeyForBox` (hashing exaggeration,
covering mesh tiles and covering DEM `Grid*`s), which `RenderObjectLayer::restand` and `RenderLandmarkLayer::restand`
use to skip unchanged placements when far-horizon mesh tiles change; `RenderLandmarkLayer::Placement` also caches its
`placementKey` string. Charlotte z17 terrain pan on Metal: CPU (`render − gpu`) 2.66 to 2.24 ms (render p90 8.56 to
7.97 ms), map-thread allocations 5.75k to 5.07k (p50 4.48k to 3.87k). NYC Midtown z16.5 pitch 65 on Metal: CPU 3.14 to
2.60 ms, render p99 35.5 to 22.2 ms, p90 allocations 8.8k to 6.1k.

**Frame allocations, shared tile covers and Metal upload descriptor caching** (`terrain.43`).
`mtl::UploadPass::buildAttributeBindingsReused` populates a member scratch vector instead of allocating a binding vector
per drawable upload, and `mtl::Drawable::upload` rebuilds its `MTL::VertexDescriptor` and resets its cached pipeline
state only when the attribute or instance bindings actually change. `RenderTerrain::computeMeshCover` caches its result
per frame so `Renderer::Impl::render` reuses the cover computed in `RenderOrchestrator::createRenderTree`.
`TilePyramid::update` shares `util::tileCover` results across sources via `TileParameters::tileCoverCache`, reuses
dense `mln::unordered_set` scratch members (`retainScratch`, `ancestorsScratch`, `nextRenderedScratch`,
`drawnFromScratch`) instead of per-frame `std::set`s, and updates `renderedTiles` in place. `RenderObjectLayer::place`
points `Placed::placement` directly into the held tile buckets and gathered vector instead of copying every placement
and model name, and `PlacementController::placementIsRecent` doubles the update period while the camera moves without
scaling (`stretch = 2`). Charlotte z17 terrain pan on Metal: map-thread allocations 7.5k to 5.75k a frame (p50 4.87k to
4.48k, p90 16.6k to 9.28k), CPU frame time (`render − gpu`) 4.17 to 2.66 ms, render p90 12.07 to 8.56 ms.

**Per-tile terrain elevation keys, lazy drape UBOs and in-place object restanding** (`terrain.43`).
`CrossTileSymbolIndex` now keys each overscaled symbol tile on its own DEM tile (`RenderTerrain::elevationKeyForTile`)
and clears its sampler cache only when the loaded DEM tiles change (`demTilesKey`), so far-horizon mesh cover changes no
longer invalidate every symbol bucket's elevations and viewport test. `RenderTarget::updateDrapeGlobalUBO` now runs only
when a drape target actually renders (instead of for every target on every frame) and drops `persistent = true`.
`RenderObjectLayer::restand` stands objects in place without copying `placed` and skips `arrange` (and its cast upload
and shadow-map invalidation) when no object's ground moved. `RenderTerrain::updateElevationIndex` checks loaded DEM
tiles without allocating when unchanged, and `dilateCover` uses a dense hash set. Charlotte z17 terrain pan on ANGLE:
render ms mean 8.73 to 7.05 ms (p50 5.78 to 4.70, p90 14.04 to 11.27), p90 allocations 20.4k to 15.4k.

**Metal buffer reuse and bind-version caching** (`terrain.43`). `mtl::Context::trackCommandBuffer` attaches a
completion handler to every command buffer a `RenderPass` encodes (view, offscreen targets and headless), advancing
`completedFrameSerial` once a frame's command buffers finish on the GPU. `mtl::BufferResource::update` writes in place
when the buffer's `lastBoundFrame <= completedFrameSerial`, and otherwise swaps in a completed `MTL::Buffer` of the same
size and usage from a bounded retirement pool (`acquireReusableBuffer`/`retireBuffer`, pruned after 60 idle frames, 16 MB
cap) instead of calling `newBufferWithBytes` and releasing the old GPU buffer every frame. `mtl::RenderPass::bindVertex`
and `bindFragment` also now record `BindInfo::version` (and a monotonic `bufId` instead of a raw pointer) so unchanged
buffer bindings are skipped or updated with `setVertexBufferOffset`/`setFragmentBufferOffset` rather than re-bound on
every draw. Same Charlotte z17 pan on Metal: render ms mean 6.48 to 5.06 ms (p50 4.99 to 3.96, p90 10.44 to 9.06, p99
19.93 to 10.49), GPU 2.56 to 2.15 ms. Test: `MetalRenderable.BufferResourceReusesBuffersAfterGPUCompletion`.

**Landmarks on new ground** (`terrain.43`). When only the terrain's elevation index, exaggeration or bare DEM changes,
`RenderLandmarkLayer::restand` stands the gathered placements again in place—reusing each placement's cached footprint
grid, bare heights and fitted `ModelGround`, and bumping `version` only when a landmark's ground actually moves—without
regathering or re-running `findContained` (which keys on `placementsVersion`, bumped only when the placement set
changes). `uploadCasts` uploads only after `build` changes the casts, `writeDrawables` skips disabled off-screen
drawables, and `updateUniforms` defers `writeDrawables` to `receive` when shading is present. Same Charlotte z17 pan on
Metal: render ms p90 12.07 to 10.44 ms (mean 6.75 to 6.48 ms), map-thread allocations 7.5k to 6.8k a frame (p90 16.6k to
10.8k).

**Terrain drapes** (measured at `terrain.41`, same path): with terrain the map thread takes 6.8–9 ms a frame against
4.0 without (p90 15–17 against 6.5), and the GPU 2.6–4.7 ms against 1.3, of which the terrain depth pass is 0.3–0.5,
the shading maps 0.4–0.7 and the drape targets 0.02–0.04 (they are re-rendered only when their content changes), so
the drapes' GPU cost is small; the CPU difference is not yet split by cause.

**Where terrain's frame goes** (`terrain.46`). `RenderingStats` now times the terrain path: `terrainUpdateTime`
(`RenderTerrain::update`) and `drapeTime` (the drape target pool with the mesh cover it is built from, the per-target
signatures, and the drape targets pass, encoding included), both CPU seconds summed over frames, and counts
`numDrapeTargetsCreated` (a target with a new texture), `numDrapeTargetsReused` (one taken from the pool's kept
targets) and `numDrawablesAdded` (every layer's `stats.drawablesAdded`, plus terrain tiles). `mbgl-pan` prints them a
frame. `numTerrainTiles` counts the terrain drawables switched on, not those kept for a pan back. (`terrainTweakerTime`
and `terrainDepthTime`, never written, are gone.)

Profiled with `sample` on Metal over `mbgl-pan` (Charlotte uptown z17, pitch 60, the app's full scene, 393 × 852 @2x),
the same style with and without terrain. With terrain the map thread spends, in shares of the thread:
`TilePyramid::update` +7.4 points, of which the vector sources' per-tile covers (`util::tileCover` under an elevation
provider, GL JS's per-tile zoom) +5.2: `TileZoomFunction` 2.0, the DEM's elevation ranges 2.7, the elevated frustum
test 0.4; the drape targets (`RenderTarget::render`) +1.8; the terrain depth pass +1.3; the mesh cover +1.3 (`dilateCover`
0.4). `drapeTime` is 0.06–0.15 ms a frame on Metal and 0.33–0.73 ms on ANGLE, `terrainUpdateTime` 0.01–0.05 ms. So
the drapes themselves are cheap while the view keeps its tiles; they cost when tiles come in. Three changes:

- **The tile zoom function's tile count.** `TileZoomFunction::operator()` integrated `cos^p` over the camera's pitch
  range (ten `pow`/`cos`) for every node of the cover, though it depends only on the camera's distances, which are the
  same for every tile of a Mercator cover. It is kept for the last pair of distances (`countedTileZ`,
  `countedCenter3D`) and computed again only when they change, so the answers are bit for bit the same. The function's
  share fell from 1.2% of the map thread to 0.1%, `util::tileCover` 3.7% → 2.0%, `TilePyramid::update` 7.4% → 4.5%
  (Charlotte, following camera). Test: `TileLod.TilesOfSeveralCamerasGetTheirOwnCameraZooms`.
- **Drape targets for tiles that come back.** `TexturePool` dropped a tile's target, its texture and its bake, the
  frame the tile left the mesh cover, so a pan back made a new texture and rendered every draped layer into it again.
  Now `createRenderTargets` first retires the targets of tiles that left (`retire`) to a list of kept targets, the
  most recent first, within a budget in half-size targets (a full-size one counts 4): `TexturePool::keptBudgetFor`
  gives 32 at `High` (a half-size target with its mips and stencil is about 2.3 MB, so up to about 75 MB), 16 at
  `Balanced` and 8 at `Battery`, set each frame from the render quality (`setKeptBudget`).
  A tile without a target takes its own kept one back if it is of the size wanted (`takeKept`), with its bake: its
  `bakedCoverage` and `bakedSignature` still say what it holds, so the targets pass bakes it only if its content
  changed while it was away. Failing that, a new tile takes a target the budget pushed out in the same call
  (`spare`), which would otherwise be freed, rather than a new texture; `RenderTarget::setDrapeTileID` with another
  tile forgets the bake (`hasRenderedContent` off, so it bakes at once whatever the drape budget). A kept target is
  never taken by a new tile: on a pan back and forth the tiles entering on one side took the targets of those leaving
  the other, and nothing was left to come back to. A target replaced for its size goes to the kept list too, so a
  tile that changes size and back takes its old bake. Terrain off (`removeStaleRenderTargets({})`) and a failed
  allocation (`renderTargetFailed`) drop every kept target.
- **Terrain and raster drawables for tiles that come back.** `RenderTerrain::update` removed a tile's mesh drawable
  (and on Metal its depth drawable) as soon as the tile left the cover. Now the last 16 tiles that left keep them,
  switched off (`retainedTiles`, the most recent first), with their `tilesWithDrawables` binding; the surface and depth
  groups keep the same tiles, so Metal's shared drawable buffer still lists both in the same order. Kept tiles count as
  related to the mesh for the DEM textures, so the texture a kept drawable samples (and on OpenGL its array layer)
  stays while it is kept, and a tile coming back is shown again unless `shouldRebind` or a replaced drape says
  otherwise. `RenderRasterLayer` takes the other layers' `pruneOrRetainDrawables` (`terrain.44`): in a continuous map
  the drawables of a tile that left are kept, switched off, for the 20 most recent tiles, a tile coming back is
  switched on in `updateExisting`, and its drawables are built again only if its bucket changed (a new bucket's
  vertices are newer than the drawables) or its masking did.

Measured with `mbgl-pan` (Charlotte uptown z17 pitch 60, 400 frames; NYC Midtown z16.5 pitch 65, 600 frames;
`--camera pan`, east and west so tiles leave and come back, and `follow`; medians of 3 interleaved runs of
`terrain.45` with the counters against `terrain.46`; drape and target-pass ms a frame, drape targets a frame):

| Backend, scene, camera | Drape CPU ms | Targets pass GPU ms | Targets made | Targets baked | Taken back |
|---|---|---|---|---|---|
| Metal, Charlotte, pan | 0.100 → 0.068 | 0.05 → 0.04 | 0.06 → 0.02 | 0.18 → 0.14 | 0 → 0.04 |
| Metal, Charlotte, follow | 0.108 → 0.096 | 0.06 → 0.08 | 0.16 → 0.11 | 0.30 → 0.29 | 0 → 0.05 |
| Metal, NYC, pan | 0.096 → 0.093 | 0.08 → 0.07 | 0.10 → 0.04 | 0.48 → 0.43 | 0 → 0.06 |
| Metal, NYC, follow | 0.129 → 0.112 | 0.19 → 0.16 | 0.21 → 0.14 | 0.60 → 0.58 | 0 → 0.06 |
| ANGLE, Charlotte, pan | 0.325 → 0.151 | 0.20 → 0.09 | 0.06 → 0.02 | 0.18 → 0.14 | 0 → 0.04 |
| ANGLE, Charlotte, follow | 0.718 → 0.581 | 0.50 → 0.41 | 0.16 → 0.11 | 0.30 → 0.29 | 0 → 0.05 |
| ANGLE, NYC, pan | 0.488 → 0.477 | 0.36 → 0.33 | 0.10 → 0.04 | 0.44 → 0.43 | 0 → 0.06 |
| ANGLE, NYC, follow | 0.532 → 0.595 | 0.40 → 0.45 | 0.21 → 0.14 | 0.60 → 0.61 | 0 → 0.06 |

Whole frames are not compared: on this machine, interleaved runs of the same GPU work differed by up to 80% in GPU
time, far more than these changes move. On ANGLE vertex arrays made a frame fell from 0.3 to 0.2 (Charlotte pan) and
1.3 to 1.2 (NYC follow). The following camera's zoom swings across an integer level, which bakes every drape again
(as GL JS does), so its bakes barely move.

The background layer's tile quads and object models swapping with their far variants are still built again on a
pan back; both are cheap (a shared quad, a model's instances). What remains of the drapes' cost on a pan is tiles new
to the view, and tiles whose vector layout zoom changes as the camera moves (GL JS's per-tile zoom gives a tile a new
overscaled zoom, so its draped content is new and bakes again). Tests: `DrapeTargetPool.ATileComingBackTakesItsOwnTarget`,
`.ANewTileTakesOnlyATargetTheBudgetPushesOut`, `.KeptTargetsStayWithinTheBudget` (OpenGL),
`ReturningTiles.APanBackMakesAndBakesNoDrapes` (`objects/terrain`, `terrain/fill-extrusion-occluded`: a pan of a
viewport's width and back makes and bakes no drape, takes targets back, builds at most 2 drawables, 6 before, and
draws the same image).

**Porting.** Native only; nothing changes in the web fork. In an engine porting it: keep a drape target's bake with
the target (the coverage it was baked from), hand a kept target only to its own tile, and make a target given to
another tile forget what it baked. Terrain tiles kept for a pan back must keep the elevation data they sample alive.

**Frame cap on Android** (`terrain.33`). `MapView.setMaximumFps(fps)` slept the render thread for the rest of the frame
interval after each frame. A frame asked for inside the interval is now held and asked for again when it ends
(`MapRenderer.holdForMaximumFps`), so the render thread never sleeps; `0` or less removes the cap, and it may be changed
at any time (60 at rest, the display's rate during a gesture, lower in battery saver). iOS has
`MLNMapView.preferredFramesPerSecond`, which sets the display link's rate and may also be changed at any time.

**Idle frames.** `IdleFrames.AStillMapDrawsNoFrames` (`test/renderer/idle_frames.test.cpp`) loads the
`objects/terrain`, `objects/lamplight-terrain`, `landmarks/lawn-objects` and `decks/shadow` scenes in a continuous
map with every entrance animated (`reducedMotion` off), lets them settle for 6 s and counts frames over the next 2 s:
none. Plant growth, the landmarks' rise and hold, the flags' wave and tile fades all stop asking for frames once
they end, and the shading's caches do not invalidate a still view.

**Build flags.** iOS (`build-ios.sh`, Bazel `--compilation_mode=opt`): `-O2 -DNDEBUG -g0`, thin LTO only with
`--release`. Android (`build-android.sh`, AGP's release variant is CMake `RelWithDebInfo`): upstream compiles the
core with `-Oz`, for size; the fork compiles it with `-O2` (`android.cmake`), as iOS, with `-DNDEBUG`; LTO only with
`--release` (`-Pmaplibre.lto`), as before.

### Fixes in `terrain.47`

Regressions on `parchment/main` since `terrain.43` and older test faults, each with its test:

- **Metal scissor.** `mtl::RenderPass::currentScissorRect` was never initialised (upstream since #3676), so whether an
  all-zero rect (what `PaintParameters` gets when none is set) reached the encoder, as a zero-size scissor that drew
  nothing, depended on the memory. A pass now starts with the whole target as its scissor, and an empty rect means
  scissoring off, as OpenGL's `ScissorTest` treats it. `DrawableOverrides.{StencilMarkedQuadMasksTheNextOne,
  DepthOverrideTestsAndWritesInPlaceOfTheOwnMode}` failed for it.
- **Collision debug boxes.** `SymbolBucket`'s constructor took the layout's symbol instances by `const &&`, which
  copied; `1ca8937d7fa` made it a real move, and `SymbolLayout::addToDebugBuffers`, run after it, read the emptied
  vector: no collision box or circle was drawn (21 render tests on Metal). It reads the bucket's instances now.
- **Prefetch tiles at another zoom.** Under terrain a vector source lays its tiles out at a zoom per tile; the prefetch
  cover, whose level of detail falls off from its own coarser zoom (upstream's globe 12bc), gave a tile the ideal cover
  also held another overscaled zoom, and so a second tile and request for the same data. Prefetch tiles the ideal cover
  holds are left out (`TilePyramid::update`). `DEMElevationProvider.StillCameraSettlesOnOneCover`.
- **GL vertex arrays.** A segment keeps its vertex array (`terrain.32`) and binds it again when its index buffer changes;
  `State<BindElementBuffer>` compares GL names, and a new buffer can take a deleted one's name, so the array kept the
  deleted buffer. `VertexArray::bind` now always sends the element buffer. `DrawableGL.DrawsWithReplacedIndexBuffer`.
- **Globe extrusions on GL ES.** The globe variant of the fill-extrusion vertex shader left the shading varyings
  unwritten, and ANGLE refused to link the program, so no extrusion drew on the globe. It writes zeros.
  `FeatureTracking.GlobeFillExtrusionAboveHorizon`.
- **Debug tile borders on OpenGL** are drawn as polylines, as on Metal: OpenGL ES guarantees only 1 px lines (ANGLE,
  the emulator), so they drew thin and 12 unit tests' images (`FeatureTracking.*`, `TileLOD.*`,
  `Annotations.DebugSparse`) did not match on ANGLE. Five ANGLE render tests ignored for it now pass.
- **Tests:** `Thread.PoolWaitAdd` (upstream's, unchanged by the fork) added tasks in a loop with no pause, though its
  comment says every few milliseconds: on this Mac the four workers never emptied the pool while the adds ran, so
  `waitForEmpty` waited for ever in the full run. It pauses a millisecond between adds. `TileCache.KeptAcrossLayerRelayout`
  stopped once the map was loaded, before the cached tiles' revalidations were sent; it waits for them (5 s at most).
  `Map.TerrainCarverRecarves` compares the cleared ground allowing one level per channel: on ANGLE the same view after
  the camera moves away and back already differs by one level on 43 anti-aliased edge pixels, carving or not.

### Fixes in `terrain.49`

- **Street level in Performance.** The apps switch to `RenderQuality::Battery` with `TerrainLoadMode::Performance`
  when the device is hot or saving power. Performance stopped the terrain mesh at z14
  (`TerrainLoadBudget::meshTargetZoom`, at most three levels past the DEM), and Battery gave every drape target the
  512 px size: at z19 over Mapterhorn's z15 DEM one texel covered about 2 m of ground, about 20 device pixels on a
  Mac, so roads, paths and parks went to blocks under sharp 3D walls, trees and labels, until the device cooled. Every
  mode now follows the view past a coarse DEM, as GL JS does: `computeMeshCover` covers to `util::DEFAULT_MAX_ZOOM`, and
  only the mode's tile cap (`maxMeshTiles`, 24 in Performance) with `coarsenFarMeshTiles` before it bounds the mesh.
  `meshTargetZoom`, `RenderTerrain::meshMaxZoom` and `maxMeshOverzoomLevels` are gone. `Battery` now gives the 4
  finest tiles nearest the camera full-size (1024 px) targets at z15 and closer
  (`RenderTerrain::batteryFullSizeDrapes`, `batteryFullSizeZoom`), none elsewhere. Tests:
  `LoadModes/TerrainDrapeModes.FollowsTheViewPastTheDEMMaxzoom` (2 px stripes over a z9 DEM at z16, in each mode with
  the quality the apps pair it with), `TerrainMeshCover.BatteryGivesTheGroundUnderTheCameraFullSizeDrapesAtStreetZoom`,
  `Scenes/ReturningTiles.AZoomInDrapesAsAMapThatStartedThere` (a pinch of 1.5 levels in `Balanced`/`High` and
  `Performance`/`Battery` settles to the image of a map that opened at the end zoom).

  Cost, `mbgl-pan --camera zoom --zoom-from 14 --zoom 19 --frames 300` over Romare Bearden Park, Charlotte (1000 × 680
  @2x, pitch 0, gesture in progress; medians of 3 runs on Metal, M4 Pro under other build load). Performance/Battery
  now bakes as Balanced does; Balanced is unchanged (its differences are run-to-run noise):

  | Mode / quality | Drapes baked a frame | Targets made | Taken back | Drape CPU ms | Render ms mean |
  |---|---|---|---|---|---|
  | Balanced / High | 0.54 → 0.55 | 0.16 → 0.16 | 0.09 → 0.09 | 0.133 → 0.226 | 3.11 → 3.17 |
  | Performance / Battery | 0.31 → 0.57 | 0.04 → 0.09 | 0.01 → 0.17 | 0.107 → 0.159 | 2.36 → 3.29 |

- **Labels on a map opened at street level.** A layer tile samples the DEM tile of its own id or an ancestor
  (`RenderTerrain::getTerrainData`). A tile of a source that ends shallower than the DEM in view, such as the z14
  basemap overscaled at z19 over z15 DEM tiles, has neither unless the map passed through that zoom and still holds
  it, so its symbols, lines, circles and extrusions drew at sea level (`dem_enabled = 0`): in Charlotte, 227 m under the
  ground, where labels drew at about half size and dimmed as occluded, and stayed so. Such a tile now gets a DEM
  composed from the deeper DEM tiles loaded under it (`RenderTerrain::composeDEMImage`: each texel the packed texel
  nearest its centre, deeper tiles over shallower, 0 m where none is loaded, the border repeating the edge), made the
  first frame it is asked for and kept while it is sampled and its tiles are unchanged (`composedDEMs`, keyed on their
  ids and revisions). Tests: `TerrainElevation.AComposedDEMTakesEachQuarterFromTheChildLoadedThere`,
  `.ALayerOfASourceEndingAboveTheDEMStandsOnTheGround` (a circle of a z12 GeoJSON tile over 2,600 m ground at z19: no
  pixel drawn before).
- `mbgl-pan --camera zoom --zoom-from <z> [--zoom-path z,z,...] [--pan-after px] [--hot-frames n]` scripts a pinch (a
  gesture in progress), optionally a spell in `Battery`/`Performance` and back; `--load-mode` and `--quality` set the
  apps' modes; `--still` prints the settled camera.

Every render and unit test passes on Metal and ANGLE: Metal render 1,645, ANGLE render 1,594, Metal unit 1,981, ANGLE
unit 2,026.

**Porting.** Native only. The web fork already follows the view in every mode. In an engine porting it: a layer tile
with no DEM of its own zoom or above must not fall back to no elevation; compose one from what is loaded under it.

### Fixes in `terrain.50`

- **Drapes after a style or paint change.** Where the renderer owns its context (iOS, Android, the headless
  frontend), a style's bottom `background` layer with a solid colour is not drawn: it becomes the clear colour of the
  frame and of every drape target (`RenderOrchestrator::backgroundLayerAsColor`, `TexturePool::createRenderTargets`).
  No drawable carries that colour, so neither the drape signatures (`PaintParameters::drapedContentSignature`,
  `perTargetDrapeSignature`) nor a target's `DrapeCoverage` changed with it, and a target whose draped drawables did not
  change (a tile with only land on it, whose layers were already loaded and unchanged) kept its old bake for good. The
  apps load their dark style over the light one when the appearance changes, so such tiles stayed in the light style,
  in view or coming back into view with a kept target. Both signatures now fold the clear colour in, and
  `DrapeCoverage::clearColor` is part of `sameContentAs` and counts as a revision change (`revisionChangedFrom`), so the
  keep-the-better-bake rule never keeps a bake of another colour.
- **The end of a paint transition.** A drape bakes a layer once per style revision, on the frame its style changed,
  which is the frame its paint transition starts on; only a raster layer's transition end was another revision.
  A vector layer whose constant paint changed (a `line-color` set at runtime) kept the colour it was changing from.
  A layer whose style object was replaced (`RenderLayer::transition(…, newImpl)` sets `restyleTransitioning`) now
  takes another revision when that transition ends; a layer only just added does not, so loading a style bakes no
  more than before.

Tests (`test/renderer/idle_frames.test.cpp`, `AppearanceChange.*`, a draped GeoJSON scene over terrain loaded in a
light style, then its dark style or a paint change, each compared with the map opened in the end state):
`.DrapesInViewTakeTheNewStyle` (99% of pixels in the light style before), `.TilesComingBackAfterTheChangeTakeTheNewStyle`
(a pan away, the change, a pan back: 11%), `.TilesLeavingAndComingBackAfterTheChangeTakeTheNewStyle` (passed before),
`.AChangeDuringAPanTakesTheNewStyle` (76%), `.ALayerChangedAloneTakesItsNewColours` (3%, the transition end) and
`.PaintChangesWhileTilesAreAwayReachThemWhenTheyComeBack` (11%). They are unit tests rather than render tests because
kept targets and drawables exist only in a continuous map.

Every render and unit test passes on Metal and ANGLE: Metal render 1,645, ANGLE render 1,594, Metal unit 1,987, ANGLE
unit 2,032.

**Porting.** Native only; GL JS draws the background as a layer into its drapes. In an engine porting it: whatever a
drape target is cleared to is part of what it bakes, and a paint transition's end is a change of look.

### Terrain worker, range cache and drape beneath (`terrain.51`)

The last three items of the web fork's "Terrain and draping" section, and the tunnel walls taking the sun's shadow
(see [Tunnel cuts](#tunnel-cuts)).

**Drape beneath.** The web fork's `MapOptions.drapeBeneath` (off by default in GL JS, on in the web app) puts every
background, fill, line, raster, hillshade and colour-relief layer into one drape under every other layer, with one
terrain pass, keys the drape on the draped layers alone, and draws no terrain pass when no layer is draped. Native's
terrain (upstream `feature/terrain-3d`) has always drawn this way, and has no other mode: every draped layer group
renders into each tile's drape target (`RenderTarget::renderDrapedLayerGroups`), the terrain mesh is drawn once at
`RenderTerrain::TERRAIN_LAYER_INDEX` (−1000), under every layer, and the drape signatures fold only the draped groups
(`drapedGroupCount`), so a label or circle entering its zoom range bakes nothing. A layer hidden, muted or out of its
zoom range is not a render item, so its group leaves the orchestrator, as the web's `_renderableLayerIds` leaves it
out. The one difference was a style with terrain and nothing draped: the web draws no terrain at all, so 3D layers
stand on ground that is not drawn and nothing in front hides them, where Native drew the mesh with an empty drape,
which wrote depth. `Renderer::Impl::render` now skips the terrain surface group in the opaque and translucent passes
when no render item is a draped layer: one not muted of type background, fill, raster, hillshade or colour relief, or
a line whose group is draped (or not built yet). As on the web it is judged from the style's layers, not from the groups
built so far: judged from the groups, a frame whose background group was not built yet drew no ground, and the ANGLE
render suite lost `decks/shadow` and `tunnels/shadow*` two runs in three. A bottom `background` drawn as the clear
colour (`RenderTreeParameters::solidBackground`), which the drapes are cleared to, counts as draped; the depth pass the
symbols' occlusion reads still runs, as the web's. The per-run mode (`drapeBeneath: false`) is not ported: the app
does not use it. Tests: `render-tests/terrain/drape-beneath` (a line after the extrusions in the style still drapes
beneath them) and `terrain/drape-beneath-none` (a block behind a ridge drawn whole), both against the web's images
(`render-web-reference.mjs` now reads the test metadata `drapeBeneath`).

**Terrain worker.** As the web's terrain worker beside the tile workers, `Scheduler::GetTerrain()` is a pool of its
own shared by every map (a weak singleton, as `GetBackground`'s pool): made on first use, ended with its last holder.
It has as many threads as the tile workers (4, `ParallelScheduler(3)`) where the web has one worker: on one thread a
pinch's burst of about 30 DEM tiles queued, and a decode took twice as long from start to end as on the shared pool
(below). Each `RenderOrchestrator` starts holding it with the first raster-dem source in its style
(the web's `RasterDEMTileSource.onAdd` warms the worker), tags it with the map's tag, waits for it to empty when the
map goes, and hands it to the tiles in `TileParameters::terrainWorker`; `RasterDEMTile` runs its
`RasterDEMTileWorker` (decode, border backfill, carving, fine-zoom upsampling) there, or on the thread pool without
one. Every raster-dem source's tiles go there, hillshade's too, as on the web. The superseded queue the web removed is
not ported. Test: `RasterDEMTile.DecodesOnTheTerrainWorkerWhileTheTileWorkersAreBusy` (every tile worker held by a
long task, a DEM tile still decodes). `mbgl-pan` prints each tile's parse time from start to end (queue included),
the terrain source's and the others'.

**Per-frame elevation-range cache.** Every source's tile cover and the terrain mesh's ask `DEMElevationProvider` for
the same tiles each frame, and each answer walks the tile's ancestors through two hash maps
(`RenderRasterDEMSource::getElevationRange`, then `getNearbyElevationRange`). As GL JS's `Terrain._minMaxCache`, the
answers of a frame are kept by tile (`DEMElevationProvider::FrameRanges`, owned by `RenderTerrain`, the "no DEM"
answer too): `RenderOrchestrator::createRenderTree` calls `RenderTerrain::beginFrame()`, which clears them, before the
sources update, and the mesh cover (`RenderTerrain::computeMeshCover`, in the same frame) reads the same ones. They
are kept for one DEM source and exaggeration, and emptied when either changes. A DEM tile arriving between frames is
seen from the next. Test: `DEMElevationProvider.AFrameKeepsItsAnswersUntilTheNextBegins`.

Measured with `mbgl-pan` on Metal over the Charlotte scene (`frame-path` style: terrain, shading, objects, landmarks,
decks; 1000 × 680 @2x, balanced load mode), `terrain.50` and `terrain.51` run alternately, three runs each, on an
otherwise idle machine:

| Camera | Measure | `terrain.50` | `terrain.51` |
|---|---|---|---|
| Pan, z17, pitch 60, 400 frames | Render ms a frame, mean | 2.76–3.76 | 2.82–3.63 |
| | Map-thread allocations a frame, mean | 3,030–3,057 | 3,034–3,046 |
| Pinch z14 → 19, pitch 0, 300 frames | DEM tile parse, start to end, mean (p90) | 6.5–8.1 ms (10–22) | 6.9–7.7 ms (12.6–13.0) |
| | Vector tile parse, mean | 11.5–13.6 ms | 12.0–14.0 ms |

The range cache moves nothing measurable here (the frame-to-frame spread is larger than the 2.7% of the map thread the
lookups took at `terrain.46`); a first version kept the answers in a `std::unordered_map`, whose `clear` frees every
node, and added 180 allocations a frame, so the map is `mln::unordered_map` (unordered_dense keeps its capacity). On
the terrain worker, one thread gave 15.7–16.3 ms (p90 33–35) and two 9.1–10.7 ms (p90 17–22); four keep the shared
pool's latency, and no vector parse can hold a DEM decode back (the unit test).

Every render and unit test passes on Metal and ANGLE: Metal render 1,648, ANGLE render 1,597, Metal unit 2,002, ANGLE
unit 2,047 (three new render tests, fifteen new unit tests with the Photorealistic 3D session's).

**Porting.** Drape beneath: draw nothing for terrain when nothing is draped, and count whatever the drapes are cleared
to as draped. Terrain worker: one decode thread for DEM tiles, apart from the vector parses. Range cache: one map per
frame from tile to range, cleared before the first cover asks.

### Fixes in `terrain.52`

- **A raster tile still loading keeps its parent drawn.** When an ideal tile is not yet drawable,
  `algorithm::updateRenderables` walks up its parents for one to draw instead. Upstream only asks the cache for a parent
  until the child has loaded (`TileNecessity::Optional`), and lowering a parent to `Optional` aborts its network
  request (`TileLoader::makeOptional`). So a slow imagery tile left its parents unrequested, and the map drew the
  prefetched tile four zooms up (`prefetchZoomDelta`), a blurry wedge, or nothing where that had not loaded either. A
  zoom in did the same to the tiles of the level it left: they became parents, their requests in flight were aborted,
  and the frame fell back to the prefetched zoom. Moving Sentinel-2 to the bottom of the imagery stack showed both: the
  z15 tiles cancelled, very low zooms drawn. GL JS requests every parent of a child that was requested, up to
  `SourceCache.maxOverzooming` (10) levels up, and keeps loading it (`_updateRetainedTiles`). With `holdParents`
  (`TilePyramid::update`: raster sources in continuous mode), every parent the walk holds is `Required`, at most
  `maxHeldParentLevels` = 10 levels above the ideal tile. A parent is still created only once the tile below it has
  tried the cache (or loaded), as upstream does, so the chain grows a cache lookup at a time and stops at the first
  drawable tile; creating the whole chain at once requested it down past the prefetched tile before that had loaded,
  and dropped and requested parts of it again (`Map.PrefetchTiles` saw 32 to 37 requests for its 10). The prefetch
  pass keeps upstream's walk. A tile already retained `Optional` that the walk then needs `Required` is raised to it
  (`retainTileFn`); the first retain used to win. Still renders (static and tile mode) are unchanged: they wait for
  every tile, so a parent would only be fetched and never drawn. A child that fails or does not exist was already
  covered: it counts as loaded, so its parent is fetched, and the tile cache keeps no tile that cannot draw, so the
  child is asked for again when it comes back into view.
- **The drape budget goes to the drapes waiting longest.** Under a per-frame drape budget (`TerrainLoadMode::Balanced`
  and `Performance`: 4 re-renders a frame), the drape pass visited the targets in the pool's order and spent the budget
  on the first dirty ones. A draped layer the app changes every frame keeps the same targets dirty every frame (one
  short animated line dirties about 10 of the 48 targets of a 2560 × 1600 view at z14), so those took the whole budget
  every frame and the others were deferred for as long as the animation ran: 55% of the ground stayed unpainted
  while the view was still, though a frame was asked for every time. Each drape target now records the frame it last
  baked (`RenderTarget::getBakedFrame`, 0 until it has, reset when the pool gives the target another tile), and the
  pass visits the drape targets oldest bake first (a stable sort, so ties keep the pool's order). A deferred target
  moves ahead of every target that baked after it, so each dirty target bakes within `ceil(dirty / budget)` frames.
  Quality mode has no budget and visits as before.

Tests: `RasterParentHold.AStalledChildKeepsItsParentDrawn` and `.ZoomingInKeepsTheParentsLoading` (a continuous map
whose child tiles never answer: only the prefetched zoom-0 tile was drawn before), `.AFailedChildShowsItsParentAndIsAskedForAgain`
(passed before), `UpdateRenderables.HeldParents*` (the walk's necessities and its ten-level stop),
`render-tests/raster-loading/missing-child-shows-parent` (a still with no children: the parent overscaled), and
`TerrainIdleDrapes.AnAnimatedLayerDoesNotStarveTheOtherDrapes` (55% unpainted before). `TerrainIdleDrapes.ARouteDrawnAgainWhileStillIsDraped`
draws a route the way the apps' directions screen does (data set, casing and line removed and added again under the
same ids, the camera still) and passed before on Metal and GL ES; no route lost in Quality mode was reproduced.

Every render and unit test passes on Metal and ANGLE: Metal render 1,649, ANGLE render 1,598, Metal unit 2,010, ANGLE
unit 2,055 (one new render test, eight new unit tests).

**Porting.** GL JS already holds raster parents and has no drape budget; nothing to port to the web. In an engine with
a per-frame cap on re-rendered drapes, hand the cap out oldest bake first.

### Fixes in `terrain.53`

- **Held raster parents are asked for ahead of the tiles in view.** `terrain.52` held a raster tile's parents while it
  loaded, but in the apps the parents of slow NAIP tiles were still never fetched. Every raster tile request went out at
  `Resource::Priority::Regular`, first in first out, and the platforms cap the requests in flight (20 in
  `OnlineFileSource`, 8 connections a host on Apple's). NAIP renders every tile on request, so the 54 tiles of an iPad
  view at z18 queued first and each parent waited behind all of them: on a slow server a parent could not arrive
  before the children it stood in for, and stalled tiles still showed the prefetched tile four zooms up. The unit tests
  missed it because their stub file source answers at once and queues nothing. Now `TilePyramid::update` collects,
  before the walk over the ideal tiles, the parents (up to `algorithm::maxHeldParentLevels`) of every ideal tile not
  yet drawable, and a tile it creates among them calls `Tile::requestAhead()`: a raster tile asks with
  `Resource::Priority::High` (`TileLoader::setPriority`), which the online file source dequeues before the regular
  requests. It is set before the parent's cache lookup returns, so no request is reissued; the priority drops back to
  regular once the tile has data, as it does for every tile. Measured with the default resource loader (database and
  online file source) against a proxy that stalls one tile in six of the view: in 25 s, no parent was requested
  before, 16 z17 parents after.

Test: `RasterParentHold.AHeldParentIsAskedForAheadOfTheTilesInView` (the parent's network request goes out `High` and
the stalled child's `Regular`; `Regular` for both before).

Every render and unit test passes on Metal and ANGLE: Metal render 1,649, ANGLE render 1,598, Metal unit 2,011, ANGLE
unit 2,056 (one new unit test).

**Porting.** GL JS leaves request order to the browser, which also caps requests a host; a native engine with a request
queue should put a parent held for loading tiles ahead of them.

### Fixes in `terrain.54`

- **Drapes baked on the frames after a change run the draped layers' tweakers.** `Renderer::Impl::render` skipped the
  tweakers of the draped layer groups whenever the frame's draped content signature was unchanged
  (`skipDrapedTweaker`), on the grounds that no drape re-renders then. Many drapes do bake on such frames: the targets
  the per-frame budget put off (`TerrainLoadMode::Balanced` and `Performance`, 4 a frame; see `terrain.52`), a target
  keeping an older bake while content loads once the loading ends, a target the pool made, and a target whose bake had
  a shader still linking. On the Android apps' GL ES those bakes came out blank: on a still directions screen at
  2560 × 1600 (the Pixel Tablet emulator, Balanced), most drape tiles of the view showed only the background, and
  the route line stopped at their edges. Running every tweaker on every frame filled them; turning off the GL uniform
  allocator's relocation (`UniformBufferAllocator::defragment`) did not. Metal and ANGLE draw those bakes whole, so the
  GL ES half was not traced further. The tweakers are now skipped only on a frame in which no drape target can bake:
  the signature is unchanged and no target `mayBakeUnchanged()`, which is a target that has not baked yet, one the budget
  deferred or whose bake had a shader still linking (`bakeOwed`, set on `Deferred` and on an incomplete bake, cleared
  when it bakes), or one holding an older bake for content still coming (`holdingForContent`). A still, loaded map still
  skips them. `RenderingStats::numDrapeTargetsRenderedWithoutTweakers` counts drape targets rendered on a frame that
  skipped them; it stays 0.
- **The landmark tiles requested and cancelled over and over** were the two style loads the Android app makes when it
  opens (the bundled style, then the refreshed one): each relays out every source. A still map after them loads and
  relays out nothing.

Test: `TerrainIdleDrapes.DrapesBakedOnTheFramesAfterAChangeRunTheirTweakers` (Quality and Balanced; every ground tile
held back, then all released in one frame, so the drapes bake over the following unchanged frames; with the old rule
712 bakes in Quality and 3,708 in Balanced skipped the tweakers, now none, and the ground is painted whole).

Every render and unit test passes on Metal and ANGLE: Metal render 1,649, ANGLE render 1,598, Metal unit 2,012, ANGLE
unit 2,057 (one new unit test).

**Porting.** An engine that skips the uniform updates of layers drawn only into drapes must not skip them on a frame
in which any drape renders, including drapes put off from an earlier frame.

### Fixes in `terrain.55`

- **A route laid over a deck whose top tilts across had a sawtooth edge.** `routeOverlay` gave all four corners of each
  3 m quad the height of the drawn top under the route's centreline, plus the 6 or 8 cm lift. Where a deck's top
  tilts across its width (a sidewalk or road deck on sloping ground), its true depth, written before the routes, stood
  above that height on the uphill side, so the route and casing were hidden along it in one triangle per quad: in
  guidance at zoom 19–20 the route's edge was serrated. Each corner now takes the drawn top under itself
  (`topZ(surface, hit.segment, corner)`, the centreline's height where no top covers it), as does its `lift`. The web's
  `route-overlay.ts` makes the same change, and `route_overlay.json` is regenerated from it.

Test: `RouteOverlay.EachCornerLiesOnTheDrawnTopUnderIt` (a deck 0.6 m higher on one edge than the other; every vertex
its lift over the top under it). `RouteOverlay.MatchesTheWebMeshAndSpansForMeasuredRoutes` passes against the new
golden.

**Porting.** Lay a draped overlay's corners on the surface under each corner, not under its centreline, whenever the
overlay is depth-tested against that surface with a lift smaller than the surface's tilt across the overlay's width.

### Fixes in `terrain.56`

- **A line repainted often was never drawn near the camera.** Any paint change replaces a layer's tweaker
  (`RenderLayer::layerChanged`), and `RenderLineLayer::update` rebuilt every drawable whose tweaker was not the current
  one. Each rebuild goes through the new-tile budget (`Context::allowNewTileBuild`), and the guided route's gradient
  changes every metre driven, so its tiles were rebuilt, put off and rebuilt again: in guidance the route near the car
  was missing, and only its `line-occlusion-opacity` pass showed, as a jagged band along building bases. A paint change
  that keeps the drawables' program and binders now hands them to the new tweaker (`LineLayerTweaker::structure`, from
  `RenderLineLayer::drawableStructure`: dasharray, gradient and pattern on or off, and which data-driven paint
  properties are constant); any other still rebuilds.
- **No tile starves under the new-tile budget.** The budget goes to layers in style order, so while earlier layers find
  new tiles every frame (the camera easing under terrain), a later layer's tile could wait for good. A tile put off for
  8 frames in a row (`Context::maxDeferredFrames`) now builds over the budget (`deferredFrames`, aged in
  `resetNewTileBuildBudget`).

**Porting.** Keep a layer's drawables across paint changes that leave their shader variant alone, and give a per-frame
build budget an ageing rule so the last layer in style order still gets its tiles.

### Fixes in `terrain.57`

- **Android releases are built without LTO.** With `-flto`, and only then, every line drawn with an elevation
  profile or as hidden parts (`line-occlusion-opacity`) had a sawtooth along one edge: one triangle per subdivided
  piece, on the guided route and its casing in guidance (seen on the Android emulator, phone and Android Auto). The same
  commit built without LTO draws them clean; the two builds' code differs in nothing else. Until the cause is found (an ODR clash or undefined
  behaviour the whole-program pass exposes; the ext-buffer layout and `PolylineGenerator::vertexSource` are the first
  suspects), `build-android.sh --release` leaves LTO off. The Android library grows by a few MB; nothing else changes.
- **On the Android emulator the guided route still came and went.** The emulator mitigation
  (`RenderOrchestrator::enableAndroidEmulatorGoldfishMitigation`, on whenever `inEmulator()`) drops every layer's
  drawables at the start of each frame, so every tile is new every frame and the new-tile budget, sized for real devices,
  could never cover them: the layers last in style order, the guided route among them, drew for one frame in 8 under
  `terrain.56`'s ageing. With the mitigation on, the budget is unlimited. Devices are unaffected.

### Render quality

`Map::setRenderQuality(RenderQuality)` (`include/mln/map/render_quality.hpp`, `terrain.36`) trades the costliest
drawing for frame time, for a low-end device, Low Power Mode or battery saver; it may change at any time. `High`, the
default, draws exactly as before (the render suite is unchanged). The web fork has no equivalent: its only such knob is
the shading's `shadowMapSize`.

| | Sun shadows | Ground occlusion | Full-size terrain drapes (moving / still) | Near object models | Landmarks' detailed models |
|---|---|---|---|---|---|
| `High` | the shading's `shadowMapSize` (2048) | on | 16 / 24 | out to 850 px | from their zoom |
| `Balanced` | at most 1024 px | on | 8 / 12 | out to 500 px | half a zoom level later |
| `Battery` | off | off | 4 / 4 at z15 and closer, else none | none (far models only) | never |

Drape targets kept for tiles coming back (see "Where terrain's frame goes" above): 32 half-size targets' worth at
`High`, 16 at `Balanced`, 8 at `Battery`. Labels, roads, the terrain's shape and the walls' lighting are the same in
every tier. On a Charlotte uptown view
(z17.5, pitch 60) `Balanced` changes 1.4% of the pixels (softer shadow edges, slightly blurrier far ground) and
`Battery` 38% (no shadows or occlusion, so the ground and the walls' feet are flat-lit). Where each applies:
`shadingAt` in `map.cpp` (the shading handed to the renderer), `RenderTerrain::drapeSizesFor`, `nearPixelsAt` in the
object layer and the landmarks' `detailed` rule. Apps: iOS `MLNMapView.renderQuality` (`MLNRenderQualityHigh`,
`Balanced`, `Battery`), Android `MapLibreMap.setRenderQuality(MapLibreMap.RENDER_QUALITY_HIGH | _BALANCED | _BATTERY)`
(JNI `nativeSetRenderQuality`). Render tests take `["setRenderQuality", "balanced"]`. Tests:
`TerrainMeshCover.ALowerRenderQualityGivesFewerFullSizeDrapes`,
`.BatteryGivesTheGroundUnderTheCameraFullSizeDrapesAtStreetZoom`.

### Anti-aliasing (MSAA)

Upstream draws the screen single-sampled on both platforms: Android's `EGLConfigChooser` rejected every config with
`EGL_SAMPLE_BUFFERS`/`EGL_SAMPLES`, and iOS never set a sample count. Fill-extrusion walls, the terrain's silhouette,
3D objects, landmarks, decks and the route's depth-tested edge against them had stair-stepped edges, worst on a 1x car
screen. The draped ground (fills, lines) is drawn into the drape targets, whose lines carry the line shader's own
feathered edge, so it needs no multisampling. `antialiasingSampleCount` multisamples the screen pass only; the
offscreen targets (drapes, terrain depth, shadow maps, heatmap/hillshade prepare) stay single-sampled, since they are
sampled as textures or depth, not shown.

| | API | When it can change | Behaviour |
|---|---|---|---|
| Android (OpenGL ES) | `MapLibreMapOptions.antialiasingSampleCount(int)` (0, the default, is none) | when the surface is created | `EGLConfigChooser(translucent, samples)` calls `eglChooseConfig` once per count from the one asked down to 2 (halving), with `EGL_SAMPLE_BUFFERS 1, EGL_SAMPLES n`, since drivers can leave multisampled configs out of a listing that doesn't ask for them; among matches it accepts `samples <= asked`, ranked by colour format first, then fewest missing samples, then depth/stencil. Logs `MSAA samples: n of m asked`, or `none of m available` before falling back to a 0-sample config. If the window surface still has `GL_SAMPLES <= 1`, the backend draws into its own multisampled framebuffer instead (see below). Both `GLSurfaceView` and `TextureView` (`textureMode`) surfaces; the Vulkan strategies take the argument and ignore it |
| iOS (Metal) | `MLNMapView.antialiasingSampleCount` (0 or 1 is none) | any time | The view builds the screen's render pass itself: a `MTLTextureType2DMultisample` colour (`colorPixelFormat`) and `Depth32Float_Stencil8` target, `MTLStorageModeMemoryless` on Apple GPUs (private otherwise), cleared on load, colour `MultisampleResolve`d into the drawable, depth/stencil `DontCare`. MTKView's own depth target is dropped (`depthStencilPixelFormat = Invalid`) while multisampling. The count is the nearest `supportsTextureSampleCount` at or below the one asked |

Core changes for Metal: `ShaderProgram::getRenderPipelineState` sets `rasterSampleCount` from the pass's colour
texture and folds it into the pipeline cache key; `mtl::RenderPass::getSampleCount()` reports it; a drawable rebuilds
its cached pipeline state (and the clip-mask states theirs) when the pass's sample count differs from the one it was
built for, so the count can change between frames. For OpenGL ES, `gl::Context::readFramebuffer` resolves a
multisampled framebuffer into a temporary single-sampled one (`glBlitFramebuffer`) before `glReadPixels`, which ES 3.0
refuses on a multisampled read framebuffer (snapshots).

**Android fallback framebuffer.** Some GLES drivers (the Android emulator's, and Android Auto's head-unit surface on
it) expose no multisampled window config at all. `MapRenderer` passes the option to the native renderer
(`nativeSetAntialiasingSampleCount`), and `AndroidGLRendererBackend::screenFramebuffer()` checks `GL_SAMPLES` on
framebuffer 0 once per surface. When it is `<= 1` and the count asked is `>= 2`, the backend allocates an FBO with
two `glRenderbufferStorageMultisample` renderbuffers (`GL_RGBA8` colour, `GL_DEPTH24_STENCIL8`), at
`min(asked, GL_MAX_SAMPLES)` samples and the surface's size, rebuilt when the size changes. The renderable's `bind()`
binds that FBO instead of 0; `swap()` first resolves it: `glBlitFramebuffer` colour into framebuffer 0 (`GL_NEAREST`,
same size), then `glInvalidateFramebuffer` on both attachments so tiled GPUs skip the store. The buffers are deleted
with the backend, and dropped without GL calls on `markContextLost`. Snapshots go through the existing
`readFramebuffer` resolve. Cost: one full-screen blit per frame plus `samples x` colour and depth memory, which is why
a multisampled window config is preferred whenever one exists.

Memory: memoryless targets cost nothing on Apple GPUs. On OpenGL ES the window surface's multisampled buffer is the
driver's; tiled GPUs (Mali, Adreno, PowerVR) resolve it on-chip at `eglSwapBuffers`. Parchment asks for 4 at the
`High` and `Balanced` render qualities and 2 at `Battery`.

**Porting.** The web fork needs nothing: GL JS's `canvasContextAttributes.antialias` multisamples the WebGL canvas,
which is the only target that reaches the screen. Any new screen pass must load and store its multisampled targets
(or be folded into the one pass), since the iOS targets are memoryless.

### GPU timings

`RenderingStats::gpuPassMs` (per pass: 3D depth, terrain depth, shading maps, render targets, opaque, translucent) and
`gpuFrameMs` give the GPU milliseconds of the most recent frame the GPU has finished (`terrain.36`). On OpenGL ES they
come from `GL_EXT_disjoint_timer_query` (`TIME_ELAPSED_EXT` queries around each pass, `gfx::Context::beginGpuPass`,
three frames of query sets read at `endFrame`, dropped when the GPU reports a disjoint); -1 without the extension or for
a pass not drawn. On Metal (`terrain.37`) each render pass takes stage-boundary timestamps (`MTLCounterSampleBuffer`
from the device's timestamp counter set, sampled at the start of its vertex work and the end of its fragment work,
three frames of sample buffers, read once every command buffer they were taken in has completed, GPU ticks turned into
time against `sampleTimestamps`); -1 where the device cannot sample at stage boundaries. Opaque and translucent layers
share one Metal render pass, which Apple GPUs time only as a whole, so it counts as translucent and opaque reads -1. Test:
`GpuTimings.MetalReportsEachPass`.
They reach the apps with
the frame's stats: Android `MapView.addOnDidFinishRenderingFrameListener((fully, stats) -> stats.gpuFrameMs,
stats.gpuPassMs)`, iOS `-mapViewDidFinishRenderingFrame:fullyRendered:renderingStats:` (`renderingStats.gpuFrameMs`,
`gpuPassMs`). `mbgl-pan` prints their means. Charlotte z17 on ANGLE (M4 Pro): 7.8 ms, of which translucent 6.1, terrain
depth 0.7, shading 0.7, targets 0.2.

### Hiding without reload

The web doc's three ways to hide features without reloading tiles, and isolated collision layers, which share the
placement code with the symbol clip. "done (iOS/Android)": the core and both SDKs carry the APIs; Metal is run by the
render tests, and the one shader change is written in GLSL too (it touches no uniform block).

**APIs.**

| | Core (`mln::Map`) | iOS | Android |
|---|---|---|---|
| Muted layers | `setLayerMuted(layerID, bool)`; `style::Layer::setMuted`/`isMuted` | `-[MLNStyle setLayerMuted:forLayerWithIdentifier:]`, `-[MLNStyle isLayerMutedWithIdentifier:]` | `Style.setLayerMuted(String, boolean)`, `Style.isLayerMuted(String)` |
| Symbol clip | `setSymbolClip(layerIDs, std::optional<Geometry<double>>)` | `-[MLNMapView setSymbolClipArea:forLayerIdentifiers:]` (`MLNPolygon`/`MLNMultiPolygon`, `nil` clears) | `MapLibreMap.setSymbolClip(List<String>, @Nullable Geometry)` |
| Isolated collision layers | `setIsolatedCollisionLayers(layerIDs)`, `getIsolatedCollisionLayers()` | `MLNMapView.isolatedCollisionLayerIdentifiers` | `MapLibreMap.setIsolatedCollisionLayers(List<String>)`, `getIsolatedCollisionLayers()` |

The render tests take `["setLayerMuted", id, bool]`, `["setSymbolClip", [ids], geometry | null]` and
`["setIsolatedCollisionLayers", [ids]]`.

**Muted layers.** `muted` is a field of `style::Layer::Impl` that `LayerProperties`, `serialize()` and the style diff's
`hasLayoutDifference` ignore, so muting changes the layer like a paint property does (a new `Impl`, the tweaker
rebuilt) and never lays its tiles out again. `RenderOrchestrator::createRenderTree` keeps a muted layer among the render
items, so its source is required, its buckets are built, `RenderLayer::update` keeps its drawables and its symbols are
placed (and still collide), but passes `false` to `markLayerRenderable` (`RenderLayer::isMuted`). That takes every layer
group the layer owns out of the orchestrator, along with its render target (heatmap, hillshade, color-relief), so
neither the offscreen pass, the main passes nor the drape see it. The drape signature counts draped groups and their
drawables, so muting a draped layer re-renders the drape textures, as GL JS's `_renderableLayerIds` fingerprint does. A
muted first background layer is not turned into the clear colour. Unmuting registers the groups again; their drawables are
current, so it costs one frame. `querySourceFeatures` and `queryRenderedFeatures` still find a muted layer's features,
as in GL JS.

**Symbol clip** (`text/symbol_clip.{hpp,cpp}`, GL JS's `symbol_clip.ts`). `SymbolClip` keeps the layer ids and each
polygon's rings in mercator `0..1` with their bounding box. `SymbolClip::tester(bucketLayerIDs, canonical)` returns an
empty function unless one of the bucket's layers (the keys of `SymbolBucket::paintProperties`, so naming one layer of a
shared bucket clips them all) is named and a polygon's box overlaps the tile; otherwise a test of tile-unit points with
GL JS's `holds` rule (every point inside one polygon by even-odd ray casting, holes counted, and no segment strictly
crossing one of its edges). `Map::setSymbolClip` hands a new `shared_ptr<const SymbolClip>` to
`UpdateParameters::symbolClip`; `Placement::placeSymbolBucket` and `TilePlacement`'s intersection pass build the tester
into the `PlacementContext`, and `Placement::clipSymbol` tests each symbol's anchor after the cross-tile duplicate
check, recording `JointPlacement{false, false, false}` and skipping collision, so the symbol takes no space, fades out
and is not added to `seenCrossTileIDs`. A new clip (or a new set of isolated layers) makes the orchestrator place again
on the next frame (`placementUpdatePeriodOverride = 0`), GL JS's `placement.setStale()`.

**Isolated collision layers.** `CollisionGroups(crossSourceCollisions, isolatedLayers)` gives each isolated layer
(looked up by the bucket leader's id, the layer GL JS places a bucket under) a group of its own, `++maxGroupID` with a
predicate on that id, ahead of the per-source groups. With any isolated layer, the shared group's predicate becomes
`collisionGroupId == 0`; with none it stays empty, upstream's fast path. `UpdateParameters::isolatedCollisionLayers`
carries the set. GL JS fixes it in the map's constructor; here it is a setter on the map that applies from the next
placement, which the apps call before the style loads.

**Negative extrusion height.** `shaders/fill_extrusion{,_pattern}.vertex.glsl` return
`gl_Position = vec4(-2, -2, -2, 1)` when the evaluated `height` is below 0, before it is clamped; the four Metal vertex
functions in `mtl/fill_extrusion.hpp` (roofs and instanced walls, plain and pattern) do the same with the raw height,
uniform or attribute, returning a zeroed `FragmentStage` at that position. Feature state reaches the height through
the paint buffers as before. Vulkan and WebGPU are not changed. The upstream test `fill-extrusion-height/negative`
drew a negative height flat at the base; its image is now the web fork's render, which leaves that feature out.

**Hook points for later steps.**
- B4 (drape beneath, terrain): a pass that draws layer groups through the orchestrator inherits muting. Anything that
  walks the render items or layers directly (a drape-beneath layer list, a draped-content key) must skip
  `RenderLayer::isMuted()`.
- B6 (shading): the shadow and light-map caster list must skip `RenderLayer::isMuted()` (GL JS:
  `layer.muted || layer.isHidden(zoom)`), and the extrusion depth shader must start with the same `height < 0.0`
  early-out as `fill_extrusion.vertex.glsl` (GL JS adds `opacity <= 0.0`, which Native's uniform opacity does not need
  per vertex), so a hidden building casts no shadow and gives off no lamplight.

**Differences from GL JS.**
- Muting lives on the layer's `Impl`, so loading a style again starts every layer unmuted; GL JS keeps a muted layer
  through a diffed `setStyle` that leaves it unchanged.
- An unknown layer logs an error rather than firing an `ErrorEvent`. `setSymbolClip` with a geometry other than a
  Polygon or MultiPolygon is ignored with a warning (GL JS's types do not allow one).
- Plugin layers (`RenderPluginLayer`, built with `MLN_WITH_PLUGINS`) ignore `markLayerRenderable`, so muting does not
  hide them yet.

**Tests.** Unit: `SymbolClip.*` (GL JS's `symbol_clip.test.ts` cases, plus a shared bucket and a non-polygon),
`CollisionGroups.*` (GL JS's three cases, plus isolated layers apart from each other), `Map.LayerMuted` (pixels, the
source still loaded, serialisation untouched, a muted background, an unknown layer), `Map.MutedSymbolsAreStillPlaced`,
`Map.SymbolClip` and `Map.IsolatedCollisionLayers` (rendered symbols from `queryRenderedFeatures`); iOS
`MLNMapViewHidingTests`; Android `HidingWithoutReloadTest`. The web fork has no render tests for these, so these are new,
with `expected.png` drawn by the web fork (`v6.20.0-transit.1-terrain.7`) in headless Chromium from the `cache-style.db`
fixtures; all pass on the macOS Metal runner:
- `muted-layers/{basic, symbols-still-collide, terrain}` (`terrain`: a draped fill and an extrusion muted over the Dead
  Sea DEM; allows 0.3% for the draped fill's outline);
- `symbol-clip/{anchor, frees-collision-space}`;
- `fill-extrusion-negative-height/{feature, pattern}` (from data and from feature state; 0.1% and 0.5% allowed for a
  roof edge and pattern texels, each explained in the test);
- `isolated-collision-layers/{basic, default}`.

### Source features in an area

`SourceQueryOptions::bounds` limits `Renderer::querySourceFeatures` to an area: only the source's tiles over it are
read (`TilePyramid::querySourceFeatures`), and of their features only those whose geometry's bounding box meets it,
in the tile's coordinates, are filtered and converted (`GeometryTile::queryArea`, `meetsQueryArea`; GeoJSON tiles
too). A whole-source read converts every loaded feature, and on Android hands each to Java, which took 0.3–1.3 s on
the main thread for the painted lane arrows (`road_glyphs`) near a route; a box round a point reads a handful.
Features in a tile and its retained parent come once per tile, as without bounds.

- iOS: `-[MLNVectorTileSource featuresInSourceLayersWithIdentifiers:inCoordinateBounds:predicate:]`, Swift
  `features(sourceLayerIdentifiers:in:predicate:)`.
- Android: `VectorSource.querySourceFeatures(sourceLayerIds, bounds: LatLngBounds, filter)` (JNI
  `nativeQuerySourceFeaturesInBounds`).

A tile keeps the bounding boxes of the features of each source-layer read with bounds, in a 16 × 16 grid
(`FeatureAreaIndex`, built on the first bounded read of its data), so a later read decodes and tests only the features in
the cells the bounds cover (`terrain.33`; test `FeatureAreaIndex.FindsWhatMeetsTheAreaInLayerOrder`).

On Android the synchronous read waits for the render thread to finish the frame it is drawing, which is most of what the
lane arrows' reads cost on a busy phone (0.2 to 4.5 s on the emulator, against 0.1 to 7 ms on iOS, whose renderer runs
on the main thread). `VectorSource.querySourceFeaturesAsync(sourceLayerIds, bounds, filter, callback)` asks the render
thread to read between frames and calls `callback.onFeatures(Array<Feature>)` back on the calling thread
(`VectorSource.OnFeaturesQueried`; JNI `nativeQuerySourceFeaturesInBoundsAsync`, `Renderer::querySourceFeaturesThen`,
`AndroidRendererFrontend::querySourceFeatures` with a reply). iOS has no asynchronous form: its read never waits. The
answer arrives on the native run loop, where JNI's `FindClass` sees only the boot class loader, so the callback's class
is found at load (`VectorSource::registerNative`) and its method looked up in the JNI call (`terrain.34`; in
`terrain.33` the first answer threw `NoClassDefFoundError`). Test: `VectorSourceAsyncQueryTest` (the Android test app).

Test: `Query.QuerySourceFeaturesWithinBounds`.

### Renderer prerequisites for decks and tunnels

Step P0 of the 3D bridge decks and tunnel cuts (Parchment `docs/native/features/04b-decks-tunnels.md`). It adds the
renderer pieces that the `parchment-decks` and `parchment-tunnels` layers need. Nothing visible changes. It covers
two web fork items: "Whole depth range under terrain" and "3D depth range for custom layers".

**Depth range under terrain.** `PaintParameters::depthRangeSizeFor(layerGroupCount, terrain)` replaces the six copies
of `1 - (count + 2) * numSublayers * depthEpsilon`. With terrain on it returns 1. The main 3D, opaque, translucent and
legacy-layer passes in `RendererImpl::render` pass `parameters.terrain != nullptr`. Drape and offscreen render targets
pass `false`. Under terrain, the terrain mesh, extrusions, elevated lines, plugin 3D layers and custom layers therefore
draw into [0, 1], whatever the layer count. That matches GL JS's `setDepthRangeFor3D(null)`. The 2D sublayer slices
that `depthModeForSublayer` gives start at `depthRangeSize`. Under terrain they are clamped to 1, the far plane, so a
2D drawable that is not draped stays behind every 3D surface, as before. Symbols and circles already turn their depth
test off under terrain. Custom layers get the range as `CustomLayerRenderParameters::depthRangeFor3D`
(`std::array<float, 2>`, a copy of `depthModeFor3D().range`). The Metal host tweaker already set it on the encoder
under terrain.

**Per-drawable overrides** (`include/mln/gfx/drawable.hpp`, applied by the GL and Metal backends):
- `setStencilModeOverride(std::optional<gfx::StencilMode>)` replaces the tile clipping mask for 2D drawables and the
  group's `stencilModeFor3D` for 3D ones: test, reference, write mask and operations.
- `setDepthModeOverride(std::optional<gfx::DepthMode>)` replaces the depth test function and write mask, even with
  `enableDepth` off. Its `range` is a fraction of the drawable's own range, which is the 3D range for 3D drawables and
  the sublayer slice for 2D ones. For example, `{.func = Always, .mask = ReadWrite, .range = {1, 1}}` writes the far
  end of the 3D range, the tunnel layer's `gl.depthRange(far, far)`. `resolveDepthMode(PaintParameters&)` gives the
  mode that is drawn: the drawable's own mode (including `depthMaskFor3D`), or the override.
- Colour off: `setEnableColor(false)` now turns off colour writes on both backends, whatever the drawable's
  `ColorMode` (`resolveColorMode()`). Before this change, GL and Metal followed the `ColorMode` alone. Every existing
  colour-off drawable (the fill-extrusion depth pass and plugin depth-only passes) already had a disabled `ColorMode`.
- GL (`DrawableGL::draw`) sets the resolved depth mode, the stencil override when one is set, and the resolved colour
  mode. Metal (`mtl::Drawable::draw`) builds a depth-stencil state of its own when either override is set. It keys the
  state on a hash of the depth function and mask and every stencil field, sets the reference, and sets the depth range
  in the viewport. The pipeline state is rebuilt when `enableColor` changes. Because an override can leave its own
  stencil reference on the encoder, Metal's `LayerGroup` and `TileLayerGroup` now set the 3D stencil reference before
  each 3D drawable that uses it, through the render pass's cache rather than the raw encoder.

**Stencil clear around a group.** `LayerGroupBase::setClearsStencil(true)` makes a group clear the stencil before and
after it draws, in any pass where an enabled drawable of the group draws. This is done with
`PaintParameters::clearStencil()` (in `mtl::{LayerGroup, TileLayerGroup}` and `gl::{LayerGroupGL, TileLayerGroupGL}`;
Vulkan and WebGPU ignore it). The clear before runs ahead of the group's tile clipping masks. `clearStencil()` resets
`nextStencilID` and forgets the cached masks, so the next group that clips draws them again. Two fixes make the clear
cover everything:
- Metal draws the clear quad over the whole target. Before, it covered only the z0 world tile, which missed the sky
  past the horizon and the world copies.
- GL sets the stencil write mask to `0xFF` before `glClear`. Before, a test-only mode left the mask at 0, and the clear
  wrote nothing.

**Render pass clears on Metal.** `mtl::RenderPass` applies the descriptor's `clearDepth` and `clearStencil` as
`LoadActionClear` on the depth and stencil attachments, as GL and Vulkan already did; it used to apply only
`clearColor`. The offscreen stencil is memoryless, so without the clear it started each pass undefined. On Apple
silicon that dropped every draw of a pass at random, even draws with the stencil test off (the depth-override pixel
test, whose drawables don't enable the stencil). A 3D drawable that does enable it tests `NotEqual` against
`stencilModeFor3D()`'s reference, so leftover stencil could also hide it before any clip mask was drawn. The offscreen
readback logs the command buffer's error when the GPU fails a frame.

**Clip-z bias.** Shaders use this in place of polygon offset, for example the deck's paint and route overlay
(`polygonOffset(-2, -2)` on the web). It moves a clip-space position toward the camera by `bias` of the depth range,
which acts like polygon offset's constant term: `vec4 clip_z_bias(vec4 position, float bias)` in
`shaders/_prelude.vertex.glsl` (`z - 2 * bias * w`, since GL's clip z spans twice the range) and
`float4 clip_z_bias(float4, float)` in `mtl/common.hpp` (`z - bias * w`). No uniform block changes.

**Porting notes.** A stencil sequence such as the tunnel's (mark the lid and the mouth with colour off, reset the depth
there at the far plane, then draw the bore where the stencil equals the mouth) is one group with
`setClearsStencil(true)`. In that group, each drawable carries its stencil and depth overrides, and draw priority sets
the order.

**Tests.** The unit tests in `test/renderer/drawable_overrides.test.cpp` are built for GL and Metal, and were run on the macOS Metal runner; GL was only compiled, and needs an Android run:
- `PaintParameters.DepthRangeIsWholeUnderTerrain` and `.DepthRangeNarrowsWithLayerCountWithoutTerrain` (the web's
  `painter.test.ts` cases).
- `CustomLayerRenderParameters.DepthRangeFor3D` (the web's `draw_custom.test.ts`).
- `DrawableOverrides.DepthOverrideRangeIsAFractionOfTheDrawablesOwn` and `.ColorOffWritesNoColor`.
- Two pixel tests through real layer groups:
  - `.StencilMarkedQuadMasksTheNextOne`: a quad marks the stencil with colour off, and the next quad is drawn only
    inside the mark. A mark made before the group is cleared, and the group's own mark doesn't outlive it.
  - `.DepthOverrideTestsAndWritesInPlaceOfTheOwnMode`: a depth test of ALWAYS with write off, then a far-plane reset
    with colour off, then the drawable's own test.

The render test `terrain/depth-range-layer-count` is `line-elevation/draw-order` (a tunnel, a viaduct and two
extrusions over terrain) plus 20 transparent copies of the line layer. Its `expected.png` was rendered by the web fork
(`v6.20.0-transit.1-terrain.7`) in headless Chromium with `scripts/parchment/render-web-reference.mjs`, and it is
identical to draw-order's image. That script renders any render test with the web fork. It serves `local://` from the
flat fixtures in `metrics/integration`, and it reproduces draw-order's committed image exactly.

### Bridge decks

Bridges are drawn as 3D decks Barrelman bakes, ported from the web app's `web/src/lib/map-decks/baked/` (not the web
fork: the web draws them as a custom layer). The plan is the app's `docs/native/features/04b-decks-tunnels.md`; P1 (the
data path), P3 (the layer that draws them) and P5–P8 (road beds and roofed decks, what stands on the decks, raised
lines and labels, the route overlay, the apps' calls) and P9 (the decks' sun shadows and occlusion) are done, below.

**Formats** (`src/mln/decks/`).
- `mesh_file`: `BRM1` meshes. Little-endian magic `0x314d5242`, the header's byte length, the offset of the first
  stream (`12 + align4(length)`), the JSON header, then the streams position (×3), normal (×3), colour (×3), low colour
  (×3), bias, spread (×3), ground, lift, and the indices. Version 1 has no lift stream (drawn exaggerated as a whole,
  `DeckMesh::lifted` false); version 2 stores every stream as `float32` and indices as `uint32`; version 3 stores
  position, ground and lift as `int32` multiples of the header's `quantum`, difference-coded (position per component,
  stride 3), normals as `int8`, colour slots as `uint8`, bias and spread as `float32`, indices as difference-coded
  `int32`, each stream padded to 4 bytes. Sums are taken in integers and scaled in doubles before rounding to `float`,
  as the web's typed arrays do. The checks and their messages are the web's (`Invalid bridge mesh size/header/
  metadata/streams/indices`, `Unsupported bridge mesh`), except that every version's indices are checked against the
  vertex count (the web checks only version 3's).
- `deck_tile`: `BDT1` blocks: magic `0x31544442`, the header's byte length, the JSON header `{decks, lengths,
  failed?}`, then one `BRM1` mesh per deck, each 4-byte aligned. `deckField` walks a vector tile's top-level fields
  (varint, 64-bit, length-delimited and 32-bit wire types; any other ends the walk) for field 20.
- `deck_cover`: `deckCover`, whether the decks stand in for the flat bridges (the web's `cover.ts`), for P3.

**Decoded data.** Every version is normalised into one interleaved vertex, `DeckVertex` (40 bytes):

| Offset | Attribute | Type | Value |
|---|---|---|---|
| 0 | position | `float ×3` | mercator units about the mesh's `origin`; z likewise |
| 12 | normal | `int8 ×4`, normalised | x, y, z × 127 (version 3 as stored; floats rounded); w 0 |
| 16 | slots | `uint8 ×4` | palette slot at street zoom, below it, 0, 0 (the web's `a_color.x`, `a_low.x`; baked meshes leave y and z 0) |
| 20 | bias | `float` | metres drawn toward the eye |
| 24 | spread | `float ×3` | a painted line's way out (mercator units a metre) and half width |
| 36 | lift | `float` | metres per unit of exaggeration past 1; 0 in a version 1 mesh |

Indices are `uint32`. The ground stream is read and checked but not kept: nothing draws it. `DeckMesh` also holds the
version, origin, `ranges` (index offsets of paint, rails and routes), and the surfaces from the header, parsed with
rapidjson (full precision) into `Stand{Chain, DeckSurface}` and `UnderWay` lists (`under`, `tracks`), every field the
web's `deck.types.ts` declares; required fields missing or of the wrong type throw `Invalid bridge mesh metadata`. The
web defers the surfaces to a second worker message; here they are read with the streams.

**Tile worker.** `GeometryTileData::getRawData()` hands back the bytes a vector tile was read from
(`VectorMVTTileData` keeps them). `GeometryTileWorker::parse` builds a `DeckBucket` for a layer of the internal type
`parchment-decks` (`style::DeckLayer::Impl`, `DeckLayerProperties`)
before the check that skips a group whose source-layer the tile lacks, so pieces are read from a tile with no
`bridge_decks` features. The bucket holds:
- `pieces`: `decks::readTilePieces(data)`, null when the tile has no field 20, otherwise the decoded `DeckTile`
  (`pieces` of `{file, mesh}`, and the `failed` decks Barrelman could not bake) or the `error` that stopped decoding
  (logged once, as `ParseTile`). Decoded once per data pointer: a process-wide map from the bytes' address to weak
  pointers of the bytes and the pieces, so overscaled tiles and re-parses reading the same bytes share them while any
  bucket holds them.
- `missing`: ids of the layer's source-layer features (filtered as other buckets are) whose `mesh` is not a
  content-addressed `.brm` name, a deck listed twice taking its last listing, as the web's `missing` does.

`hasData()` is true when either is present; a tile with neither gets no bucket. `upload` does nothing yet. A tile parsed
without a renderer (unit tests) has no dynamic texture atlas, so `~GeometryTile` skips releasing its textures then.

**Tests.** `DeckMeshFile.*`, `DeckTile.*` and `DeckCover.*` port the web's `mesh-file`, `deck-tile` and `cover` vitest
suites (not the web's split-tile and deferred-surface cases: native decodes a tile's pieces together, on its tile
worker; `mesh-index` belongs to the per-mesh path, which is not ported). Golden files in
`test/fixtures/parchment/decks/` were dumped by running the web's own TypeScript decoders (`mesh-file.ts`,
`deck-tile.ts`, fixtures from `baked/fixtures/deck-tiles.ts`) on its `.brm` fixtures, a version 1 mesh built from the
version 2 one as its test does, and four tiles; `DeckMeshFile.MatchesTheWebDecoderForEveryVersion` and the `DeckTile`
cases compare every stream, index and surface field within a relative 1e-6. `DeckBucket.*` runs the tile worker on
vector tiles with and without a `bridge_decks` layer, an unreadable payload, and two tiles sharing bytes.

#### The deck layer (P3)

**APIs.**

| | Core | iOS | Android |
|---|---|---|---|
| Decks | `Map::setDecks(std::optional<DeckOptions>)`, `getDecks()`, `getDecksCovered()`; `MapObserver::onDecksChanged(version, covered)` | `MLNMapView.decks` (`MLNDeckOptions`, `nil` = off) | `MapLibreMap.setDecks(@Nullable DeckOptions)`, `getDecks()` |

`DeckOptions` (`include/mln/map/decks.hpp`): `detailSourceID`, `deckSourceLayer` (`bridge_decks`), `beforeLayerID` (empty
or missing: the [object anchor](#object-anchor), or the first symbol layer when the style has none), `drawn`,
`opacity`, `hdRoads`, optional `palette` (`DeckPalette`, rgb per `deckMaterials` slot). The render tests take
`["setDecks", {...} | null]`.

**Layer.** `style::DeckLayer` (public, `include/mln/style/layers/deck_layer.hpp`, type `parchment-decks`, source and
source-layer only; `drawn`, `opacity`, `hdRoads` and `palette` live on its `Impl` like paint, so changing them never
lays tiles out again). `DeckLayerFactory` is registered in the default `LayerManager`, and core-only on Android and
darwin. Listing the style's layers gives it a plain peer, so the list never holds nil or null: darwin an
`MLNStyleLayer`, Android an `EngineLayer` (`org.maplibre.android.style.layers.EngineLayer`, a final `Layer` with no
properties of its own; `LayerManagerAndroid::createJavaLayerPeer` falls back to it for any layer type without a Java
class, and it has a native finalizer and no initializer, since only native code makes one).
`RenderDeckLayer` (`is3D()` true) draws into a plain `LayerGroup` in the translucent pass.

**Controller** (`src/mln/map/decks_controller.cpp`, map thread, from `Map::Impl::onUpdate`), the web's `applyDecks`:
the layer is in the style only while decks are set, the style has terrain and the detail source exists, as on the
web; the engine inserts, updates and removes it. While the decks cover, every layer `decks::isFlatBridge` holds (the
web's `isFlatBridge`: `transportation` lines and fills with "bridge" in the id, `road_*` layers ending " bridge") is
muted with `setMuted` (B5), and unmuted when they stop covering; layers muted by the app are left alone.

**Render layer, per frame** (`update`):
- *Tiles:* each render tile at z14+ maps to its deck tile (`deckTileOf`: itself, or its z16 ancestor); a tile draws
  unless all its area is drawn by its children (`childrenDrawn`); a tile dropped from the cover keeps drawing, its
  pieces held, until the drawn tiles cover it (`coveredBy`) — the web's `wantTiles`.
- *View:* the screen corners (top clamped to GL JS's horizon, `tan(π/2 − pitch) × d × 0.85`) in mercator, padded by a
  quarter for what is wanted and unpadded for what must be drawn to cover, both clamped to 2,500 m from the centre.
- *Cover:* `deckCover` (P1) with `missing` (a deck in view without a baked mesh), `failed` (a tile in view whose pieces
  failed), the pieces of drawn tiles in the view, those on the GPU, and the source's `isLoaded()` as `settled`.
- *Budgets:* uploads take the view's own pieces first, 4 MB a frame, the view's own up to 12 MB once the decks cover
  (the web's 4 ms and 12 ms); still mode uploads everything. Meshes not wanted are evicted once the resident bytes pass
  96 MB × clamp(physical memory / 8 GB, ⅓, 1). Pending uploads call `onInvalidate` for another frame.
- *Culling:* a part draws only while its vertex extent meets the view padded by 150 m × tan(min(pitch, 85°)).
- *Change:* when the decks drawn (sorted resident ids, exaggeration) or the cover change, `version` bumps and
  `RenderOrchestrator::updateLayers` reports `RendererObserver::onDecksChanged`, which the Android frontend and the
  snapshotter forward. The map mutes or unmutes the flat bridges and tells `MapObserver`.

**Meshes.** `decks::segmentMesh` cuts a mesh's 32-bit indices into 16-bit segments (≤ 65,536 vertices, vertices
duplicated per segment and per range) for four ranges: deck `[0, paintFrom)`, paint, rails, routes. Each part is
uploaded once as one interleaved `DeckVertex` buffer, and drawn as two passes × the non-empty ranges, ordered by draw
priority `zoom << 48 | sequence << 3 | pass << 2 | range` (coarser tiles first, as the web sorts).

**Passes** (the web's `drawPart`), each drawable with a depth override (`LessEqual`, range [0, 1] of the 3D range):
1. Colour with the touchdown bias (`a_bias` metres toward the eye, `u_per_metre` on), depth read-only.
2. Colour with true depth, depth written. Paint never writes depth (a decal); rails and routes write it in pass 2.
Paint, rails and routes take the clip-z bias (P0) of 2⁻¹⁷ of the depth range in place of `polygonOffset(-2, -2)`.
Paint draws only while `hd > 0`, rails from z17.5. Below opacity 1, pass 1 is skipped and pass 2 writes no depth; the
shader outputs premultiplied `colour × opacity` with the alpha-blended colour mode, the web's constant-alpha blend.

**Shader** (`DeckShader`: `shaders/deck.{vertex,fragment}.glsl`, `mtl/deck.hpp`; ids and blocks in
`shaders/deck_layer_ubo.hpp`). Attributes: position `Float3`, normal `Byte4` (÷ 127 in the shader), slots `UByte4`,
bias, spread `Float3`, lift, all from one interleaved buffer. Uniform blocks:
- `DeckPropsUBO` (layer, per frame, 352 B): `palette[19]` (vec4), `deck_light` (GLSL `u_deck_light`; normalised `FillExtrusionBucket::lightPosition`,
  w = intensity), `view` (drawing buffer size, hd, w unused), `params` (min line width 1 px × pixel ratio,
  exaggeration, relief strength, opacity). Relief strength is 0 until B6.
- `DeckDrawableUBO` (per drawable, 96 B): `matrix`, `eye` (xyz about the origin, w = per metre), `flags` (travelled,
  lifted, clip-z bias, depth-far). Travelled is −1 for parts (P7 sets it for routes); depth-far, `z = w`, is for P4.
The matrix is `projMatrix × scale(worldSize, worldSize, metresPerUnit(origin.y)) × translate(origin)`, in doubles,
remapped to [0, 1] clip z off GL as the terrain is; the eye is the web's `eyeOf` of the matrix before the translate.
Lighting, hd, the minimum line width and the bias are the web's `mesh-program.ts` line for line; sun shadows and
ground occlusion wait for B6. Every deck vertex takes the frame's hd: the web's shader also scales hd by a per-vertex
test of the zoom GL JS loads tiles at there (`tile-zoom.ts`, dropping to the low-zoom colours past about the camera's
distance to the centre), but `baked-bridge-layer.ts` reads its frame from `map.transform`, which the web fork's built
`maplibre-gl.mjs` does not expose, so the web always sends a zero frame and the test never runs. Native ran it, and
the far deck tops at the Brooklyn Bridge camera turned to `lowRoad` past a sharp line on both GL and Metal; it is left
out until the web's frame reaches its shader.

**Palette.** The style root metadata `parchment:deck-palette`: `{material: [r, g, b] | "hsl(...)"}`, each material
missing taking the light palette (`DeckPalette::light()`, the web's `DECK_PALETTE.light`). Read by `style::Parser`,
kept on `Style::Impl::getDeckPalette()`. `DeckOptions::palette` overrides it; the tunnels take their colours from it
too.

<a id="object-anchor"></a>**Object anchor.** The style root metadata `parchment:object-anchor` names the layer the decks
and tunnels go under when no `beforeLayerID` is given: the web's `firstLabelLayer`, the first symbol layer after the
flat tree and furniture layers, written by the style export. Read by `style::Parser`;
`Style::Impl::getObjectAnchor()` gives it while the style has that layer. Without it the decks go under the first
symbol layer and the tunnels on top of the style, as before.

**Differences from the web.** `missing` comes from the deck tiles' buckets in view, not a feature query; pieces are
decoded with their tile, so a tile in the cover always has them (no per-tile read-ahead, retries or per-mesh fetch
path); budgets are bytes, not milliseconds.

**Tests.** Unit: `DeckPalette.*` (the web's `hsl` case and the metadata), `FlatBridges.*` (against the web style's own
layers), `DeckTileCover.*`, `MeshSegments.*`, plus P1's `DeckCover.*`; `Map.DecksAndTunnelsGoUnderTheObjectAnchor`
(the anchor, one the style lacks and none). Android `RuntimeStyleTests.testListLayersWithEngineLayers`. Render tests,
macOS Metal, `decks/{arch, terrain-off, covered-mutes-flat, opacity, far-paint}` on a synthetic fixture written by
`scripts/parchment/deck-fixtures.ts` (`metrics/integration/tiles/parchment-decks/`, inserted into
`metrics/cache-style.db`): a z16 tile with the web's `arched-bridge.brm` in field 20 (its `deck-tiles.ts` helpers), a
`bridge_decks` feature and a flat bridge line, and terrarium tiles of a 15 m valley. Their `expected.png` are the web
fork's (`v6.20.0-transit.1-terrain.7`) with the web's own `BakedBridgeLayer` in headless Chromium, waiting for cover
and idle, flat bridges muted as `applyDecks` does, shading off:
`node scripts/parchment/render-web-reference.mjs --bundle scripts/parchment/reference/decks.ts <tests>`, which
reproduces `arch`'s image exactly (the script bundles the web's module workers, `mesh-worker.ts` here, from its
sources when the page asks for them). `arch` and `far-paint` allow 0.1% for parapet edge pixels. `far-paint` pitches
the arch to 75° at zoom 16.6, where its far half lies past the web's tile-zoom line: it keeps its street colour.

#### Road beds and roofed decks (P5)

The web's `roofs.ts`, `beds.ts` and `map-terrain/road-beds.ts`, carved through P2's `TerrainCarver`.

- **Roofed decks** (`decks/roofs`, `roofCuts`): a deck whose surface is `roofed` (a level of a stacked bridge under
  the one above) has the terrain carved down to its own ground under its width: `footprint(points, ground, [ground,
  ground], edges + 0.5, edges + 0.5, edges + 4.5)`, keyed `x,y` of its first point (`jsNumber`, JavaScript's
  `String(number)`). Owner `roofed-decks`, rank 2, focus.
- **Deck beds** (`decks/beds`, `bedsOf`, `bedTile`, `bedCarving`): past each grounded end of a road deck (`chain.kind
  == Road`, `grounded[end]`, the end within 1.5 m of its baked ground), the road is levelled from the deck's height,
  easing to the natural ground at no more than 6% over at most 150 m, banking 0.2 m/m to the ground beside it and
  0.5 m/m back under the deck (`BED = {reach 150, grade 0.06, shoulder 3, bankOut 15, bank 0.2, under 0.5}`). Where
  beds overlap, a pixel takes the bed whose line is nearest. Owner `deck-beds`, rank 3, focus. The natural ground is a
  `GroundSampler` over the terrain's DEM at `min(maxzoom, 15)` (capacity 24), uncarved, as the landmarks read it; a bed
  whose ground has not loaded is left out and the carvings are set again as tiles arrive (`onLoad` asks for a frame).
- **Road beds served by Barrelman** (`terrain/road_beds`, `parseBed`, `readBeds`, `bedCarving`): `tunnel_cuts`
  features of kind `bed`, filled up to the centreline's floor across the carriageway (`left_edge` metres) and
  coming down 0.5 m past it. The tunnel bucket reads them beside the cuts (`TunnelBucket::beds`), and the tunnel layer
  carves them first under its own owner, so a cut opening off a bed is carved into it, as the web's `TunnelLayer`
  does; the beds' keys join the cuts' in the build key. The property readers both share are `tunnels/served_properties`.

`RenderDeckLayer::carve` sets both deck owners whenever the decks drawn (the surface index's version) or the sampler's
tiles change, and only while the decks are `drawn` (the web passes no stands for undrawn decks); it clears them when
the layer goes, when terrain goes, or when the decks stop covering.

#### What stands on the decks, raised lines and road labels (P6)

**`DeckSurfaceIndex`** (`decks/deck_surface_index`): an immutable copy of the decks drawn, built on the render thread
whenever the deck layer's version changes while it covers (null otherwise), holding its tile pieces alive. It answers
the web's `surfaceAt` (the highest surface over a point), `standOn` (the deck an object stands on: one a linear object
runs with, `along` mercator east/south within 25°; a low deck's way under it keeps what stands beside the way on the
ground; a track the deck carries counts as the deck's) and `standing` (every stand). Heights are as drawn: `z +
(exaggeration − 1) × lift` (the web's `drawnAt`). Parts are looked up in a 2⁻¹⁷ mercator-unit grid of their stands'
bounds (`PART_CELL`); the point and segment logic is `decks/deck_surface` (`standing`, `runsWith`, `underWay`,
`onOwnDeck`, `topZ`), line for line the web's `deck-surface.ts` and `deck-mesh.ts`.

It goes three ways: `RendererObserver::onDeckSurfacesChanged` hands it to the map thread just before
`onDecksChanged` (`Map::deckSurfaceAt`, `Map::deckStandOn`, `Map::getDeckSurfaces`), `PaintParameters::deckSurfaces`
hands it to the object layers, and the deck layer reads it for beds, roofs and routes.

**Objects stand on decks** (the web's `ObjectLayer` with `standOn`/`surfaceAt`): `ObjectSpec::deck` says how a spec's
instances meet a deck (`DeckMeeting`): furniture stands at a `Point` on one; catenary masts and wires, guard rails,
fence spans and posts run `Along` one; walls and hedges keep `Clear` (an instance whose middle or either end lies
under a deck less than 3 m above the ground is dropped). A conformed span samples its ground plane on the deck where
it stands on one, but on the ground where it is half on a deck high over the ground (a span running in under it); a
point object stands at the deck's height, and its `raised` (metres over the ground, for its lamp pool) is the deck's
height over the ground. Objects are placed again when the index's version changes.

**Raised lines** (`decks/elevated_lines`, the web's `elevated-lines.ts` and `elevateLines`): while the deck layer is in
the style, the cycling ways (`bicycle_ways`), the transit ribbons (`ribbons`) and a trip's own line (layer metadata
`parchment:band: "route"`, read into `LayerMetadata::routeBand`) take `line-elevation-profile: ["coalesce", ["get",
"elevation"], ""]`; ribbon ghosts (id ending `-ghost`) `line-depth-occlusion-factor: 0`; ribbons `line-pitch-alignment:
viewport`; and the `portolan-stations` symbols the station height and anchor expressions. They are put back when the
decks go. Only layers the controller changed are put back.

**Road labels on the decks** (`decks/bridge_labels`, `decks/deck_labels`, the web's `bridge-labels.ts` and
`bridge-labels.service.ts`). Render thread: `RenderOrchestrator::raiseDeckLabels` reads each loaded tile of
`DeckOptions::labelSourceID` (default `openmaptiles`) once per deck version: its `transportation` bridges and
`transportation_name` lines near a deck (deck boxes in tile units first, so most features are never converted),
copied out over the deck at 5 m steps with the deck's height (`symbol-elevation-profile` format; a name only where it
rides one of its tile's bridges, within 6 m and cos 0.9). When the set of tiles with raised labels changes it reports
`RendererObserver::onDeckLabelsChanged` with both feature lists and the clip: the decks' footprints (the web's
`deckFootprints`, 2 m past the widest edge and the ends) and 8 m either side of each raised stretch. Map thread: the
decks controller adds GeoJSON sources `bridge-labels:transportation` / `bridge-labels:transportation_name`, a copy
`<id>:raised` of every symbol layer of the label source on those source layers right above it (`Layer::cloneOntoSource`:
layout and paint kept, the source swapped, `symbol-elevation-profile: ["get", "elevation"]`), keeps the copies'
visibility with their originals, and clips every symbol layer on those source layers out of the clip with the map's
symbol clip (B5). It removes them, and the clip, when the decks stop covering. The engine owns the symbol clip while
decks cover: an app's own `setSymbolClip` is replaced.

#### Routes over the decks (P7)

The web's `route-overlay.ts` and the route half of `BakedBridgeLayer`.

**APIs.** Core `Map::setDeckRoute(id, std::optional<DeckRoute>)`, `setDeckRouteTravelled(metres)`,
`setDeckRouteColors(std::optional<DeckRouteColors>)`, `MapObserver::onDeckRouteLaid(id, spans)`. `DeckRoute`
(`include/mln/map/decks.hpp`): `line` (the line as drawn), `distances` (metres along the route at each point; empty for
no measure), `offset` (metres right of the line), `rides` (the measured stretches that may ride a deck; empty:
anywhere). The measure is the web's `distanceAlong` over those distances (`decks/deck_routes`, equirectangular, searched
on from the segment under `from`). Route colours replace the palette's `route` and `routeCasing`; travelled ones are
the palette's. The render tests take `["setDeckRoute", id, {"line": [[lng, lat]], "distances", "offset", "rides"} |
null]`, `["setDeckRouteTravelled", metres]` and `["setDeckRouteColors", {"route", "casing"} | null]`.

A route drawn against its measure (the measure falling along the line) reports each laid stretch whole: `routeOverlay`
widens a span at both ends, as the web's `route-overlay.ts` now does; before, only its first segment was reported.

**Laying.** The routes and travelled distance ride the deck layer's `Impl` (`DeckLayer::setRoutes`, `setTravelled`;
no relayout). The route mesh is rebuilt when the routes or the deck version change: each line clipped to the drawn
surfaces' bounds, densified to 3 m, moved by its offset, laid on its own deck (`onOwnDeck`, centred), kept only where it
runs with the deck within 30° and may ride; casing 4.4 m wide 6 cm up (slot 16), route 3 m wide 8 cm up (slot 15),
each corner over the drawn top under it (`topZ`; the centreline's height off every top), about the first part's origin. The stretches laid go to `RendererObserver::onDeckRoutesLaid` (every route id, empty
while the decks don't cover) and on to `MapObserver::onDeckRouteLaid` per id.

**Drawing.** `RouteVertex` is `DeckVertex` plus `along` (44 bytes): the deck shader has a seventh attribute,
`a_along` (location 6, `float`); a vertex takes the travelled slot (two on) where `0 ≤ along < travelled`
(`u_flags.x`). Baked parts bind `a_along` to their `bias` field and draw with travelled −1, so they never shift. The
route draws after every part (draw priority `0xFF << 48`), lifted, in both passes as a part's `routes` range: biased
colour without depth, then true depth written, with the 2⁻¹⁷ clip-z bias, only while the decks cover and are drawn.

**Differences from the web.** Routes are handed over as lines rather than read from route sources
(`querySourceFeatures`), and laid as soon as they or the decks change rather than 250 ms after a source settles. A
measured route laid against its measure's direction reports only its first segment's span, as the web's does.

#### What the apps must call (P8)

- **Decks, as before:** `decks=1` on the detail source and `setDecks` (see [the deck layer](#the-deck-layer-p3)).
  Leave `labelSourceID` at its default for Parchment's style: the engine raises the road labels and clips the flat
  ones; don't call `setSymbolClip` for bridges.
- **Deck lift for the vehicle puck** (the web's `deckHeight` and `deck-lift.ts`): when guidance starts on a route, and
  again 400 ms after each decks-changed callback, sample the route every 5 m on the stretches that may ride a bridge
  (`bridgeSpans`): `lift = max(0, deckStandOn(point, direction) − terrainElevation(point))`, with the route's bearing
  at that point as the direction; read `liftAt(s)` each frame into the puck's `lift` and the camera's lift.
  iOS `-[MLNMapView deckStandOnElevationAtCoordinate:direction:]` (`NSNumber`, nil off decks; direction negative for
  none) and `-terrainElevationForCoordinate:`, delegate `-mapViewDidChangeDecks:`. Android
  `MapLibreMap.deckStandOn(LatLng, double direction)` (`Double`, null off decks) and `getTerrainElevation(LatLng)`,
  `MapView.addOnDecksChangedListener`. Core `Map::deckStandOn(latLng, {{sin θ, −cos θ}})`, `MapObserver::onDecksChanged`.
  `deckSurfaceAt` answers the highest surface without a direction.
- **Guidance route overlay** (the web's `useGuidanceRouteLine`): while decks are set and guidance draws its route, set
  `setDeckRoute("guidance", route)` with the drawn line (the lane line where there is one), each point's route distance
  as `distances`, the drawn offset (`drawnOffsetMeters`) and `rides` = `bridgeSpans(route)`; set the segment's colours
  on each focus change (`setDeckRouteColor:casingColor:` / `setDeckRouteColors(route, casing)`) and the travelled
  metres (`deckRouteTravelledDistance` / `setDeckRouteTravelled`). Hide the flat route line along the spans the
  laid callback reports (`-mapView:didLayDeckRoute:spans:` / `MapView.addOnDeckRouteLaidListener`, spans as
  start/end pairs) with transparent `step` stops, as the web's `GuidanceRouteLayer.setHidden` does. Clear it
  (`nil`/`null`, colours reset with `nil`/`resetDeckRouteColors()`) when guidance ends. Trip previews may lay their
  routes the same way, unmeasured.
- iOS: `MLNDeckRoute` (`-initWithCoordinates:count:`, `distances`, `offset`, `ridingSpans` of `MLNDeckRouteSpan`),
  `-setDeckRoute:forIdentifier:`. Android: `DeckRoute(List<LatLng>)`, `withDistances(double[])`, `withOffset`,
  `withRidingSpans(double[])` (start/end pairs), `MapLibreMap.setDeckRoute(String, DeckRoute)` (JNI
  `nativeSetDeckRoute`, `nativeSetDeckRouteTravelled`, `nativeSetDeckRouteColors`, `nativeDeckSurfaceAt`,
  `nativeDeckStandOn`).

**Battery.** Nothing here redraws on its own: the route, labels and index change only with the routes, the decks
drawn or newly loaded tiles; the bed ground asks for a frame only as its DEM tiles arrive.

**Tests (P5–P8).** Unit: `DeckSurface.*` and `RouteOverlay.*` (the web's `deck-surface` and `route-overlay` suites,
plus goldens dumped by `scripts/parchment/{deck-surface,route-overlay}-goldens.ts` into
`test/fixtures/parchment/decks/`), `DeckBeds.*`, `DeckRoofs.*`, `DeckFootprints.*`, `BridgeLabels.*` and `RoadBeds.*`
(the `beds`, `roofs`, `footprints`, `bridge-labels` and `road-beds` suites, goldens from
`scripts/parchment/deck-ground-goldens.ts`), `DeckRoutes.*` and `DeckSurfaceIndex.*` (measure, rides, drawn heights,
stacked decks), `ElevatedLines.*` (the `elevated-lines` suite, and raising and restoring on a style),
`TunnelBuild.FillsTheRoadBedsBeforeCarvingTheCuts`, `Map.DecksAnswerWhatStandsOnThemAndLayRoutes` (the arch fixture:
`deckStandOn` over the valley and not across the deck, laid spans, `rides`), `Map.DecksRaiseTheRoadLabelsOverThem`.
Render tests, macOS Metal, on the arch fixture, against the web's own `BakedBridgeLayer` and `attachBridgeLabels`
(`scripts/parchment/reference/decks.ts`): `decks/route` (an unmeasured trip route), `decks/route-travelled` (route
colours, measured, travelled to 1085 m), `decks/bridge-labels` (the bridge's name raised onto the deck, the flat one
clipped; allows 0.3% for the flat name of the road under the bridge, which native anchors elsewhere along its line).
The reference does not carve beds or roofs; on the arch fixture they change nothing visible.

#### Shadows and occlusion (P9)

The web's `mesh-shadow.ts` and the receiving half of `mesh-program.ts`, through B6's `ShadingCaster`.

- **Casting.** `RenderDeckLayer` is a `ShadingCaster`, collected by `RenderShading::prepare` beside the objects and
  landmarks. Each part gets one cast drawable in its own group (`<id>/cast`) over the deck range only (no paint, rails
  or routes), sharing the part's vertex and index buffers: `DeckCastShader` (`shaders/deck_cast.*.glsl`,
  `mtl/deck_cast.hpp`; `DeckCastUBO {matrix, params}` per drawable: the sun's clip about the part's origin, and the
  exaggeration and lifted flag, the deck shader's height rule). Depth only, `Less`, the objects' depth bias. It casts
  into the sun's map only (the web's `drawSunDepth`; decks close in no ground), and only the wanted parts while the
  decks cover and are drawn; `castKey` is the deck version, exaggeration and whether it casts, so a still view keeps
  its cached map.
- **Receiving.** The deck shader now reads the shading: `DeckDrawableUBO` gains `sun_light` and `occlusion_uv` (the
  frame's sun clip and ground-occlusion uv, about the part's origin; 224 B), the group binds `ShadingUBO`
  (`idDeckShadingUBO`) and every drawable the sun map and the occlusion (`idDeckSunShadowTexture`,
  `idDeckOcclusionTexture`), set in `receive` after the layers update. The fragment, as the web's: `shadow =
  occlusion_ground.w × sun_shade(v_sun, v_slope)`, `occlusion = v_grade × ground_occlusion(v_occlusion)` with
  `v_grade = clamp(bias / 1.5, 0, 1)` (the touchdown bias, `DeckPropsUBO.view.w`, 0 without an occlusion map), and
  `colour × (1 − shadow)(1 − occlusion) + shadow colour × shadow`, then the opacity. With no shading the maps are the
  stand-ins and nothing changes. Relief shading (terrain `shading`) was already in P3.
- **Differences.** The tunnel walls still cast no shadow (the web's tunnel layer casts with the same `MeshShadow`).

**Tests.** Render test `decks/shadow` (the arch with the shading of `objects/shadows-no-buildings`: the deck's shadow
in the valley and its own shading, against the web's `BakedBridgeLayer` among `shadowCasters` with
`createBuildingShade`; allows 0.1% for parapet edges, 0.02% differ). Every other deck, tunnel, object, landmark and
shading test is unchanged.

### Terrain carving

Phase P2 of the decks and tunnels plan (Parchment `docs/native/features/04b-decks-tunnels.md`): the web's
`lib/map-terrain` (`terrain-carver.ts`, `footprint-carve.ts`, `fill.ts`, `pad.ts`), its fine terrain
(`lib/map-style/fine-terrain.ts`) and its ground sampler (`lib/map-decks/ground.ts`), in core. Its owners: the
landmark fills (rank 0, B9, see [3D landmarks](#3d-landmarks)), the tunnels with Barrelman's road beds (rank 1, P4,
P5), roofed decks (rank 2) and deck beds (rank 3) (P5, see [Road beds and roofed decks](#road-beds-and-roofed-decks-p5)).
Indoor pads come later.

**Carver** (`src/mln/terrain/terrain_carver.hpp`). `RenderOrchestrator` owns one `terrain::TerrainCarver`
(`Renderer::getTerrainCarver()`, render thread). `set(owner, carvings, {rank, focus, widens})` and `clear(owner)`
as on the web: owners are kept apart, carved lowest rank first (equal ranks in the order owners first set carvings, as
the web's `Map` keeps them), and a set with the same keys as the last is no change. Each change publishes an
immutable `CarvingSet` (`shared_ptr<const>`, entries in carving order, focus areas, a revision) and asks for a frame.
`CarvingSet::changedSince(previous)` gives the bounds of every carving that came or went, or gained or lost its
owner's focus. `widens` is accepted for parity: the web uses it to carve over a widened pad instead of reloading,
and here every change parses the tiles it reaches again anyway, so it changes nothing.

**Carving on parse.**
- `TileParameters::carvings` hands the set to the terrain's DEM source only (`isDemSource`). A raster-dem source that
  only draws hillshade or colour relief is never carved, as on the web, where the carver touches the terrain's own
  tiles; one source drawing both terrain and hillshade shares its tiles, so its hillshade shows the carving.
- `RasterDEMTile` keeps the bytes it was given and the carvings it was handed. `RasterDEMTileWorker::parse` decodes,
  then `CarvingSet::carve` runs every carving whose bounds meet the tile on the `DEMData`, border included.
- `DEMData::set(x, y, metres)` packs the height with GL JS's `packDEMData` (round to the encoding's step), widens the
  elevation range for a pixel inside the tile, and changes `getContentRevision()`. Content revisions come from one
  process-wide counter, so a new `DEMData` never shares one with the image it replaced, even at the same address.
  Carvings read heights through `getElevation` (terrarium no-data reads 0).
- `RenderRasterDEMSource::updateCarvings`, at the start of each update, hands a new set to every tile in the pyramid
  and its cache, and those under `changedSince` bounds parse again from their bytes: no request, and a carving
  that went is gone with it.
- **Borders.** A parse that replaces a tile's DEM resets its backfill mask (`RasterDEMTile::takeReplacedDEM`), and
  `onTileChanged` then copies borders both ways for every loaded neighbour, even those whose own mask says they
  already have this tile's edge. The web's `backfillAround` copies only the arriving tile's edge into its neighbours.
- **Revisions.** `RenderTerrain`'s DEM textures (`DEMTextureEntry`) and the elevation index's grid copies
  (`ElevationGridCopy`) key on the content revision as well as the border revision, so the mesh, elevated layers, the
  camera clamp and `Map::getTerrainElevation` all see the carved ground.

**Differences from the web.** GL JS carves tiles a few at a time on the main thread inside a 16 ms frame budget, and
tops a tile carved last round with only the new carvings when an owner ranked last adds some; here the DEM worker
carves the whole set while it parses, and a change always parses the tiles it reaches again (one image decode each).
The web's frame-loop machinery (`carveTiles`, `recarveAround`, `current`, `round`) has no counterpart.

**Fine DEM zooms.** The raster-dem source option `"parchment:fine-maxzoom"` (`SourceOptions::fineMaxzoom`,
`Tileset::fineMaxZoom`; read from an inline source and from a TileJSON's overrides) extends the DEM source's tile
pyramid past `maxzoom`. A fine tile (`RasterDEMTile::fineFrom`) requests its ancestor at `maxzoom`, whose bytes the
`FileSource` usually holds already, and its worker builds it only where the carving set's focus areas meet it: the ancestor's
heights decoded, `terrain::upsample`d (bilinear, each pixel at its top-left corner, clamped at the ancestor's edge; the
web's `upsample`), packed again (`encodeHeights`: the web's `encodeTerrarium`, or `packDEM` for Terrain-RGB), and
carved. Elsewhere a fine tile parses empty and the mesh falls back to its parent. Its dimension is the ancestor's, so
borders backfill between fine and source tiles alike. The source's `getMaxZoom()` stays `maxzoom`, so the mesh
cover's coarsening is unchanged; `getElevationRange` reads the fine zooms too. Differences: no 10 s hold (the web
holds a fine tile outside every focus area until the cuts in view are known; here it parses empty and parses again
when a focus reaches it), and no fallback past the `maxzoom` ancestor (the web tries five zooms up for sparse
sources).

**Ground sampler** (`terrain::GroundSampler`, `ground_sampler.hpp`): the web's `GroundSampler`, uncarved heights at
one zoom, falling back to parents down to `minZoom`, nullopt while a tile loads, NaN where none has data, an LRU of
`capacity` tiles that never evicts what was read in this run-loop pass or the last (the web's microtask pass; here the
roll is a task on the current scheduler). `fileSourceHeights(fileSource, tileset)` loads tiles through `FileSource`
and decodes them on the background scheduler; a failed load is asked for again. `decodeHeights`/`sampleHeights`
(`heights.hpp`) are the web's.

**Shapes** (`footprint_carve`, `ground_fill`, `pad`): `footprint`/`carvedAt`/`carveTile`/`tileUnder`,
`groundFill`/`fillAt`/`fillTile` and `pad`/`paddedAt`/`padSamples`/`padHeight`/`carvePads`, line for line, with
the web's single-precision scratch buffers. `cutCarving`, `fillCarving` and `padCarving` wrap them as `Carving`s.
`groundFill` runs in one call where the web steps it a millisecond at a time; the caller picks the thread. The
landmark coverage it reads (`Coverage`) is the landmarks' `planCoverage`, copied over by the landmark layer.

**Tests.** Unit: `FootprintCarve.*`, `GroundFill.*`, `Pad.*` and `TerrainCarver.*` (the vitest suites; the
carver's frame-loop cases become set and `changedSince` cases, plus encoding, revision and focus cases),
`CarveGoldens.*` (`test/fixtures/terrain_carving/carve_tile.json`: the web's `carveTile` and `carvePads` run on one
sample tile, every changed pixel matched within 1 mm), `FineTerrain.*`, `GroundSampler.*`; engine:
`Map.TerrainCarverRecarves` (heights through `getTerrainElevation`, draped lines bending into the cut, the ground
back after a move, pixels identical after a clear) and `Map.FineDEMZoomsOnlyWhereCarvingsFocus` (a cut too narrow
for the source's pixels shows only through focused fine tiles, which never request their own zoom). Render tests,
macOS Metal: `terrain-carve/{cut, recarve-on-change}` over the Dead Sea DEM, with a test-only operation
`["setTerrainCarving", owner, {"rank", "focus", "cuts": [{"key", "points": [[lng, lat], ...], "floor", "top",
"inner", "shoulder", "outer", "fill"}]}]` (no cuts clears the owner). Their `expected.png` are the web fork's
(`v6.20.0-transit.1-terrain.7`) with the web's own `TerrainCarver` in headless Chromium, from the `cache-style.db`
fixtures; both allow 0.35% for the far-field draped grid lines, which differ by 0.22% with nothing carved.

### Tunnel cuts

Phase P4 of the decks and tunnels plan (Parchment `docs/native/features/04b-decks-tunnels.md`): road tunnels cut into
the terrain at their portals, ported from the web app's `web/src/lib/map-tunnels/` (`tunnel-layer.ts`, `cut-tile.ts`,
`portal-mesh.ts`, `flat-tunnels.ts`) and the `muteFlatTunnels`/`applyDecks` orchestration in `maplibre-strategy.ts`.
Not a web fork feature: the web draws them as a custom layer.

**API.**

| Core (`mln::Map`) | iOS | Android |
|---|---|---|
| `setTunnels(std::optional<TunnelOptions>)`, `getTunnels()` (`include/mln/map/tunnel_options.hpp`) | `MLNMapView.tunnels` (`MLNTunnelOptions`, `nil` = off) | `MapLibreMap.setTunnels(@Nullable TunnelOptions)`, `getTunnels()` |

`TunnelOptions` holds `tunnelCutsURL` (Barrelman's `tunnel_cuts` tiles, `{z}/{x}/{y}`), `beforeLayerID` (unset or
missing: the [object anchor](#object-anchor), or the top of the style when the style has none), a `TunnelPalette`
(`surface`, `concrete`, `parapet`, each an optional colour, the bore drawn in concrete) and `objects`, whether the
map's 3D objects are drawn. Each colour unset takes the deck material of the same name from the style's
`parchment:deck-palette`, or the light palette without it, so the apps pass none; one set overrides the style's. iOS
`MLNTunnelOptions.surfaceColor`/`concreteColor`/`parapetColor` are nullable and `nil` by default; Android's
`TunnelOptions` colours are nullable `Integer`s, null from `TunnelOptions(url)` (its JNI call passes a bit per colour
set; the `DEFAULT_*_COLOR` constants are gone). A separate struct from P3's `DeckOptions`, as planned. The render
tests take `["setTunnels", {"tunnelCutsURL", "beforeLayerID", "palette": {"surface", "concrete", "parapet": [r, g,
b]}, "objects"} | null]`, each optional but the URL.

**Controller** (`tunnels::TunnelController`, map thread, owned by `Map::Impl`). Applied on `setTunnels`, on style
load and on every `Map::Impl::onUpdate` (so a layer added later is judged too; it guards against its own changes).
While the options are set, `objects` is true, the URL is not empty and the style has terrain, it adds the vector
source `parchment:tunnel-cuts` (tiles `[tunnelCutsURL]`, zooms 0-14) and the layer `parchment-tunnels` (that source,
source-layer `tunnel_cuts`, minzoom 15) before `beforeLayerID` or the object anchor, keeps the layer's colours in step
with the palette and the style's,
and replaces a source whose URL changed. Otherwise it removes both. A new style starts afresh. The layer is
registered core-only in the default, darwin and Android `LayerManager`s; on iOS it is listed in `MLNStyle.layers` as a
plain `MLNStyleLayer`.

**Flat-tunnel muting** (`tunnels/flat_tunnels`, the web's `flat-tunnels.ts` and `muteFlatTunnels`). Each layer is
judged once, from its type, source-layer and serialized filter: a `line` layer is a flat tunnel when its source-layer
is `transportation` or `bicycle_ways` and its filter asserts `brunnel == "tunnel"` or `tunnel == true` (not under a
`!`), or when it is a `transportation` line whose filter never mentions "tunnel". The cycling ways and transit
ribbons (`bicycle_ways`, `ribbons`) are drawn at their own depth and never muted; the web's third exclusion, route
bands, has no source-layer and can't be a flat tunnel. A muted layer's `line-opacity` becomes
`["step", ["zoom"], was, 15, muted]`, `muted` being `["case", underground tunnel, 0, was]` on `transportation` and 0
elsewhere, and `was` the layer's own opacity, or 1 where it has none or it depends on zoom. Its own value is restored
when the tunnels go, and a layer that leaves the style is judged again if it comes back. Muting through the opacity, as
the web does, not `setLayerMuted`: only underground tunnels go.

**Cut tiles.** A `TunnelBucket` (`renderer/buckets/tunnel_bucket`) is built on the tile worker for a tile with a
`tunnel_cuts` layer: each feature's properties through `tunnels::parseCut` (the web's `parseCut`: the line as 1e-7
degree steps, profiles in decimetres, `at`/`open`/`kind` checks, piers in pairs, `face`, `cover` when it has a value per
bore vertex, `under`, `shared`). Native reads the properties through its own MVT reader, where the web reads the
protobuf by hand off the map's worker (`layerProperties`). The road beds riding in the same tiles are read in P5.
`at` and `open` must be whole numbers here. The source covers the view as the web reads it: `TileParameters::
boundsCoverPadding` (set by the orchestrator for a source drawn by a tunnel layer) replaces the frustum cover with
`util::boundsCover`, the z14 tiles over GL JS's `Transform.getBounds` (the four corners on the ground, the top brought
down to the horizon) and 0.15 of a tile further each way, at the camera's overscaled zoom; no prefetch, cap or
empty-tile pruning for it.

**Building** (`tunnels/tunnel_build`, `tunnels/portal_mesh`, `tunnels/mesh`; render thread, in
`RenderTunnelLayer::update`). The cuts of every render tile, sorted by x then y and each key once, are built about an
origin (the map centre in mercator units, moved when the centre leaves it by 1e-3) whenever the set of keys, the
origin, the terrain's exaggeration or the layer's colours change: `portalMesh` per cut (heights exaggerated), the
`shared` headwalls joined (`joinHeadwalls`), and the floors' vertex ranges and ends kept. Line for line the web's:
`outline`, `quad`, `triangle`, `along`, `truncate`, `headwallFrame`, and the constants (`KERB` 0.6, `MARGIN` 0.9,
`HEADWALL` 3, `BORE_DRAWN` 15, `CAP` 0.15, `FOOT` 0.5, `SKEW_LIMIT` 1.5). Nothing is drawn below zoom 15 or without
terrain.

**Carving.** Each cut carves two footprints (`carvingFor`, the web's `carving`): its floor, from where it opens to 3 m
inside the portal (the sill), carved 0.5 m past the walls and banking up by 4 m, the walls' tops beside it; and the
ground over the first 6 m of bore (all of it with `cover`) filled to the crown, falling away 4.5 m behind the face. Each
joined headwall fills the ground behind it (`backfill`). They go to P2's `TerrainCarver` as owner `tunnels`, rank 1,
with focus, so the fine DEM zooms are served under them. `PaintParameters::terrainCarver` hands the layer the
renderer's carver; it clears its owner, and its drawables, when the layer is removed or the terrain goes. A layer
out of its zoom range or hidden is not updated, so the orchestrator releases it after its sources update (not from
`markLayerRenderable`, which flips each layer off and on again for every source before its own); the ground goes back
as it does when the web's layer builds nothing below zoom 15.

**Drawing** (`RenderTunnelLayer`, `is3D()`, Translucent pass). One plain `LayerGroup` with `setClearsStencil(true)`,
one drawable per step, in draw priority order, each with P0's depth and stencil overrides (so neither backend falls
back to the group's 3D state):

| # | Mesh | Colour | Depth | Stencil |
|---|---|---|---|---|
| 0 | walls | on | LessEqual, write | Always, keep |
| 1 | lid | off | LessEqual, no write | Always, ref 1, replace |
| 2 | mouth | off | LessEqual, no write | Always, ref 2, replace |
| 3 | lid | off | Always, write, range {1, 1} (the far plane) | LessEqual ref 1, keep |
| 4 | mouth | off | Always, write, range {1, 1} | LessEqual ref 1, keep |
| 5 | floor | off | LessEqual, write | LessEqual ref 1, keep |
| 6 | walls | on | LessEqual, write | LessEqual ref 1, keep |
| 7 | bore | on | LessEqual, write | Equal ref 2, keep |
| 8 | floor, exposed ranges | on | LessEqual, write | Equal ref 2, keep |

Stencil masks are 0xFF, blending and culling off. Step 8 draws the floors whose ends are not both on a DEM tile of
zoom 17 or finer carved with the current carvings (`RenderTerrain::carvedTiles`, `RasterDEMTile::carvedWith`), the
web's `exposedFloors`. As on the web it is still under the bore's `EQUAL 2` test, so it only shows through a mouth;
that is the web's behaviour, kept for parity rather than fixed here.

**Shader** (`TunnelShader`: `shaders/tunnel.{vertex,fragment}.glsl`, `mtl/tunnel.hpp`). Interleaved `float3` position
(mercator units about the origin, heights in mercator units too), normal and colour, 36 bytes; `uint16` indices in
65,535-vertex segments. `TunnelDrawableUBO {mat4 matrix; vec4 light}`: the matrix is `projMatrix ×
translate(origin × worldSize) × scale(worldSize, worldSize, metres per mercator unit at the centre)`, remapped to
Metal's [0, 1] clip z as the terrain mesh is; the light is the style light's cartesian position, turned by the
bearing when anchored to the viewport, normalised (the web's `styleLight`). The colour is the web's mesh program with
the deck-only inputs off (no palette materials, relief strength 0, street detail 1, no bias, spread, lift, sun shadow
or occlusion): `lit = mix(0.62, 1, mix(dot(n, light) / 2 + 0.5, n.z / 2 + 0.5, 0.6))`, `colour × mix(max(lit, n.z), 1,
smoothstep(0.85, 0.95, n.z))`. P3's `DeckShader` is that program with its palette materials, and reads only palette slots (`a_slots` into
`u_palette`); tunnel vertices carry their colours, so the tunnels keep a program of their own rather than give the
deck shader a second colour path.

**Drawables rebuilt when cleared.** The meshes are built only when the keys, origin, exaggeration or colours change,
so an update whose layer group has no drawables but whose walls are built adds the drawables again. The Android
emulator's GL mitigation (`Renderer::enableAndroidEmulatorGoldfishMitigation`, turned on by `MapRenderer` in the
emulator) clears every layer's drawables before each frame; the tunnels were drawn for one frame and then never
again, while their tiles loaded, rendered and carved as usual. Real devices don't take that path. The mitigation is
now callable on every backend (it was GL-only), so `Map.TunnelsRedrawAfterTheirDrawablesAreCleared` runs it on Metal.

**Sun shadows.** `RenderTunnelLayer` is a `ShadingCaster`, as the web's `TunnelLayer` is (`MeshShadow`): the walls,
with the deck's cast program (`DeckCastShader`, not lifted, scale 1 since the walls are built at the terrain's
exaggeration) and the deck casts' depth bias, in a cast group of their own, drawn into the sun's map about the tunnels'
origin. `castKey` is a count bumped with every set of walls, and the origin.

**Taking the sun's shadow** (`terrain.51`). As the web's `TunnelLayer.receiveSun` hands the sun's frame to the deck mesh
program, every coloured step (walls, bore, exposed floors) is shaded by the sun's map: `RenderTunnelLayer::receive`
(called by `RenderShading::prepare` after the decks) gives the tweaker the shading's uniforms (`ShadingUBO`, at
`idTunnelShadingUBO`), the sun's depth map (`idTunnelSunShadowTexture`, the 1×1 stand-in without one) and the sun's
light matrix translated to the tunnels' origin (identity without a sun map); `TunnelDrawableUBO` gains `mat4
sun_light` (144 bytes). The vertex shader carries `v_sun = u_sun_light × position` and the deck's slope, `v_slope =
sqrt(1 − n.z²) / max(|n.z|, 0.2)`; the fragment shader is the deck's without the occlusion (the web passes the tunnels
no occlusion map, so their grade bias is 0): `shadow = u_occlusion_ground.w × sun_shade(v_sun, v_slope)`, `colour ×
(1 − shadow) + u_shadow_color × shadow`. `u_occlusion_ground.w` is the shadow's alpha times the ground's opacity, as
the web's `shadowAlpha × groundOpacity()`. In GLSL the style light is `u_tunnel_light`: the shading's block declares `u_light`, and GL ES refuses two
interface block members of one name in a program, which Metal and `check-glsl-ubo.mjs` do not catch. Test: `render-tests/tunnels/shadow-received` (the portal beside a casting
building: the walls and ramp inside its shadow take the shadowed ground's tint). Its image is Native's, for the reason
`tunnels/shadow`'s is; compared with the web's render of the same scene, both darken the walls inside the shadow.
Test: `render-tests/tunnels/shadow` (the portal with `setShading`). Its image is Native's: with the shading on, the web
reference harness leaves the cut uncarved and the walls shorter, though their shadow falls the same way.

**GL.** The GL path is written to the same overrides (`DrawableGL::draw` sets the stencil override on every draw;
`LayerGroupGL` clears the stencil around the group). On the Android emulator (OpenGL ES through ANGLE on
SwiftShader), the render-test runner app (`render-test/android`, `assembleOpenglDebug`) passes `tunnels/portal`,
`tunnels/holland-z17`, `decks/arch` and `decks/far-paint` against the web's images, and the SDK draws the Holland
portals in continuous mode.

**Differences from the web.**
- The cut tiles come through a vector source and the tile pyramid (its cache in place of the web's 64 tiles); a tile
  that fails to load reads as empty, as a 404 does on the web.
- No fine-terrain hold: the web holds fine DEM tiles for up to 10 s until the cuts in view are known; here a fine tile
  outside every focus area parses empty and parses again when a cut's focus reaches it (see [Terrain carving](#terrain-carving)).
- The road beds riding in the cut tiles are carved first (P5).
- The web rebuilds after a 16 ms settle timer on tile and camera events; here the keys, origin and exaggeration are
  checked every frame.

**Tests.** Unit: `TunnelCutTile.*` (the web's `cut-tile` suite, tiles written byte by byte as it writes them, plus
the layer extent Native's reader needs; the road-bed case checks the beds are not cuts), `TunnelParseCut.*` and
`TunnelPortalMesh.*` (the `portal-mesh` suite), `FlatTunnels.*` (the `flat-tunnels` suite; its style case reads
`test/fixtures/parchment/tunnels/flat_layers.json`, the web style's 148 line layers with the web's verdict on each,
through Native's own filters), `TunnelBuild.*` (carving, exaggeration, joined headwalls, exposed floors) and
`Map.TunnelsFollowTheTerrainAndMuteTheFlatTunnels` (source and layer placement, muting and restoring, gating on
terrain and objects, a new style), `Map.TunnelsCarveTheirCutsFromStreetZoom` (the render tests' cut tile carves
two footprints at zoom 18 and none at 14), `Map.TunnelsTakeTheirColoursFromTheDeckPalette` (the metadata, a colour
set over it, the light palette without it) and `Map.DecksAndTunnelsGoUnderTheObjectAnchor`. iOS `MLNMapViewTunnelsTests`; Android `MapLibreMapTest.testSetTunnelsForwardsAndReadsBack`.
Render tests, macOS Metal: `tunnels/{portal, bore-through-mouth}`, on a synthetic fixture written by
`scripts/parchment/make-tunnel-fixture.mjs` (one handwritten `tunnel_cuts` z14 tile with the web's portal-mesh test
cut, and a generated terrarium DEM, zooms 12-15 at 512 px with the fine zooms to 18; the files are in
`metrics/integration/tiles/{tunnels,tunnel-terrain}` and the runner's `cache-style.db`). Their `expected.png` were
rendered by the web's own `TunnelLayer`, `TerrainCarver` and `FineTerrain` in headless Chromium:
`node scripts/parchment/render-web-reference.mjs --bundle scripts/parchment/reference/tunnels.ts <tests>`. The
`--bundle` option bundles a module of web code with bun and runs the test's operations through it, waiting for the map
to be idle and the module's `settled()` (cut tiles read and built, every terrain tile carved) to hold twice running;
without it the script renders as before. Both allow 0.1%: the engines triangulate the carved DEM differently, so the
ground crosses the walls' feet and the mouth's lower corners a pixel apart (0.04% and 0.07% differ).
`tunnels/holland-z17` renders production data at street zoom: the Holland Tunnel's Jersey City portals at zoom 17.5,
pitch 62, from Barrelman's `tunnel_cuts` tiles and Mapterhorn's DEM (`scripts/parchment/capture-holland-fixture.mjs`
captures them into `metrics/integration/tiles/holland` and the runner's cache), set as the apps set them: no colours
and no layer, so the cuts take the dark deck palette and go under the style's object anchor. The reference hook
resolves colours and the anchor from the metadata as the engine does.

### Terrain relief shading

The terrain's slopes are lit by the style's `light`, as the extrusions are (the web's `terrainRelief()` and
`relief_shade`). Set by the terrain's `shading` (0–4, default 0; see [Spec additions](#spec-additions)); 0 draws the
terrain exactly as before.

- **Per tile** (`shading::terrainRelief`, `src/mln/shading/terrain_relief.cpp`, called by `TerrainLayerTweaker`): the
  light's unit direction from `FillExtrusionBucket::lightPosition` (turned with the bearing when anchored to the
  viewport, as the extrusions' is), the strength, the metres a tile unit spans at the tile row's centre
  (`2π · 6371008.8 · cos(lat) / 2^z / 8192`, GL JS's `earthRadius`) and the light's intensity. They ride in
  `TerrainDrawableUBO` (now 112 B: `relief_unit_metres` and `relief_intensity` in the old padding, `relief` appended).
- **Per vertex** (`terrain.vertex.glsl`, `relief_shade` in `mtl/terrain.hpp`): the normal from central differences of
  the exaggerated elevation either side, `n = normalize(−dx, −dy, 2 · step · metresPerUnit)`, then
  `slope = mix(1 − I, 1, clamp(n·L, 0, 1))`, `level = mix(1 − I, 1, clamp(L.z, 0, 1))`,
  `relief = clamp(mix(1, slope / max(level, 0.05), shading), 0.3, 1.5)`, skipped (1) at strength 0. The fragment
  multiplies the drape's colour by it before the haze.
- **Step:** 128 of Native's tile units where the web takes 64. GL JS's terrain tiles are twice the DEM's tile size
  (`deltaZoom` 1), Native's mesh tiles the DEM's own size, so a Native mesh tile is one zoom finer and 128 of its units
  span the web's 64. With 64 the slopes were measured over half the ground and came out sharper and darker than the
  web's (7.6 grey levels apart on average against 4.3).
- **Decks:** the deck shader's relief term, waiting for this, now takes the terrain's `shading` too
  (`DeckPropsUBO.params.z`), as the web's `baked-bridge-layer.ts` passes `terrain.shading`.
- **Street zooms:** the strength fades to 35% from z15.5 to z17.5 (`TerrainLayerTweaker`:
  `shading × (1 − 0.65 × clamp((zoom − 15.5) / 2, 0, 1))`), where carved bridge beds and 3D geometry carry the
  ground's shape. The web keeps the full strength.
- **The normal's reads** (`terrain.47`): the four heights are bilinear reads of the DEM, 16 texel fetches a vertex.
  `db5f8654243` replaced them with diagonal pairs (8 fetches) and `b22e5537500` with central differences over two DEM
  texels sharing the elevation's four (12 fetches, capped at 1.35). Two texels of a same-zoom DEM span 64 tile units,
  so the slopes came out sharper again and the three render tests failed on Metal and ANGLE; the step and the 1.5 cap
  are the web's again.

**Differences from GL JS.** Native binds a finer DEM under each mesh tile (the mesh tile's own zoom, where GL JS reads
one below its terrain tile), and keeps one tile zoom up to the pitch threshold where GL JS's cover coarsens with
distance, so the far slopes of a pitched view carry finer relief.

**Tests.** Unit: `TerrainRelief.*` (the web's `terrain_program.test.ts` cases). Render tests, macOS Metal and the
Android emulator: `terrain-relief/{map-light, viewport-light, exaggerated}` over the `terrain-shading` DEM, their
`expected.png` the web fork's (`v6.20.0-transit.1-terrain.7`) from `render-web-reference.mjs`. `map-light` and
`viewport-light` allow 2.5% and 0.8% for the far slopes past the ridges (the cover difference above), `exaggerated`
0.1% for a few slope edges; with `shading` 0 the same view matches the web exactly.

### Shading

The web fork's `Shading` (its `shading.ts`, `sun_light.ts` and shaders): a sun shadow map, a ground occlusion and a
lamplight map, drawn from the fill-extrusion layers marked `fill-extrusion-cast-shadows` and read by those layers, the
terrain and the flat ground. Off until the app sets it.

**API.** The options are the web's `ShadingOptions`, field for field with its defaults (`include/mln/map/shading_options.hpp`),
with two changes: `visibility` is a number and an optional `visibilityPitchRamp` `[from, to]` degrees (smoothstep), in
place of the web's `visibility(pitch)` function; and `wallShader` is `facades`, the web app's `facadeWallShader` built
in (`FacadeOptions`: `glass`, `glassMix`, `night`, `windowLight`, `windowGlow`, `litScale`, its `FacadeFlavor`).

| Core | iOS | Android |
|---|---|---|
| `Map::setShading(std::optional<ShadingOptions>)`, `getShading()` | `MLNMapView.shading` (`MLNShadingOptions`, `nil` = off; `MLNFacadeOptions`; colours are `MLNShadingColor`, offsets `CGVector` (dx east, dy north); `visibilityPitchFrom`/`To`, equal = none) | `MapLibreMap.setShading(@Nullable ShadingOptions)`, `getShading()` (`ShadingOptions`, `FacadeOptions`, public fields; JNI `nativeSetShading(float[])` in `ShadingOptions.toArray()`'s order) |

`shading::shadingFromJSON` (`include/mln/shading/shading_json.hpp`) reads the web's options object; the render tests'
`["setShading", {...} | null]` and `mbgl-render --shading <file.json>` use it.

**What the apps must call** (the web's `building-shade.ts` and `maplibre-strategy.ts` `applyBuildingShade` /
`updateSunShadow` / `setShadowMode`):
- With 3D buildings on, set the shading with `minZoom` = the `Building 3D` layer's minzoom and the web's tuning for the
  flavor: `SHAPE`, `SHAPE_BY_FLAVOR`, `TUNING`, `DAYLIGHT` and `LAMPLIGHT` of `building-shade.ts`, the theme's
  `themeShading(style, flavor)`, `edgeWidth` = `EDGE_WIDTH_CSS_PX[flavor]` × the screen scale (device pixels), and
  `facades` = `FACADE_FLAVOR[flavor]`. Turn it off (nil/null) with 3D buildings off. Set `opacity` to the buildings' opacity.
- The sun: `castShadow(now, centre)` (sun by day, moon or sky glow at night): `shadowOffset` = its `offset`,
  `heightScale` = its `heightScale`, `shadowAlpha` = the flavor's `shadowAlpha` × its `strength`. Recompute on camera
  idle and on a timer, and set the shading again.
- The walls are lit by the style light: set it to `shadeLight(offset, altitude)` (`anchor` map, `position` [1.2,
  azimuth, polar clamped to 12–58°], `intensity` `LIGHT_INTENSITY[flavor]`) each time the sun moves and after a style
  change.
- Shadow mode: "off" = `visibility` 0; "when tilted" = `visibilityPitchRamp` [2, 8]; "always" = neither.
- Terrain: `terrain.shading` = `TERRAIN_SHADING` (2.5), as `terrainSpec()` sets it ([Terrain relief shading](#terrain-relief-shading)).

**Renderer** (`RenderShading`, `src/mln/renderer/render_shading.{hpp,cpp}`, owned by the orchestrator, on
`PaintParameters::shading`):
- *prepare*, after the layers update and before their tweakers: active = enabled and zoom ≥ `minZoom`; cast layers
  are the fill-extrusion render items in style order that are not muted and have `fill-extrusion-cast-shadows`
  (`castsShadows()`: drawn and casting); the ground layer is the bottom-most, and with none the flat ground is not
  shaded even when objects or landmarks cast (the web's `groundLayer`). Fade = visibility at the pitch. Then, as on
  the web, the occlusion (`overhead()` region per half zoom, radius, sigma), the sun (`sunRegion` of the view's
  corners, unprojected onto the plane at the centre's ground height, clamped to 2,500 m × 2^(16 − zoom); floor = the
  ground there rounded to 25 m; `sunLightMatrix`) and the lights (same region as the occlusion), each with the web's
  key: a map is drawn again only when its key changes. The pure parts are `src/mln/shading/{sun_light,shading_frame}`.
- *Corners past the horizon* (`terrain.47`): the web unprojects each corner where its ray crosses that plane, behind the
  camera when the ray climbs (`screenPointToMercatorCoordinateAtZ`), and pulls it in to the reach; Native's
  unprojection stopped a climbing ray at the camera, so past pitch 70 or so at street level the region shrank to the
  ground around the camera (about 20 m) and the buildings ahead lost their shadows and looked washed out.
  `TransformState::screenCoordinateToLatLngOnPlane` crosses the plane as the web does. Tests:
  `Transform.ScreenCoordinateOnPlaneCrossesBehindTheCameraPastTheHorizon`, render `shading/street-level` (z19, pitch 75:
  the near walls and their shadows) and `shading/street-level-shadows` (z20, pitch 72), against the web's images
  (21.5% and 12.7% of the pixels apart before, outside the corner the web leaves empty past its far plane).
- *Keys:* per cast tile the bucket id, the tile, the bucket's `paintRevision` (new, bumped by feature-state updates),
  the zoom term only while `fill-extrusion-height`/`-base` still change over the tile's level
  (`changesOverTileZoom`, from the expression's covering stops) and, on terrain, the DEM texture and mapping bound under
  the tile with the exaggeration (Native's stand-in for the web's `anchorElevationRevision`). The lights key adds the
  facades' night and lit share.
- *renderMaps*, before the render targets: each map in an offscreen pass of its own with depth range 1. Occlusion:
  cast footprints from overhead (unblended, no depth) into a 1024² mipmapped RGBA8 target, then the two-pass blur at
  mip `blurLevel(sigma)`. Sun: depth into the shadow map (`shadowMapSize`²), depth test `Less`, polygon offset (1.5, 2).
  Lights: what lit buildings spill (the facades' `wall_light`) into a 1024² mipmapped target, then each caster's lamps
  (`ShadingCaster::drawLights`, added together: the web's `drawLights`), blurred by `lightBlur`.
  `RenderingStats::numShadingMapsDrawn` counts the maps drawn.
- *drawGround*: with terrain off, the region quad (`shading_ground` shader: `ground_shade`, premultiplied, alpha
  blended, no depth) just before the ground layer's group in the translucent pass.
- *Receivers:* `ShadingUBO` (176 B: sun, occlusion/ground, shadow colour, light, wall shade, tints, flags, facades) is
  the layer UBO `idFillExtrusionShadingUBO`/`idTerrainShadingUBO`; one copy has the "shaded" flag for casting layers,
  one not. The sun, occlusion and lights textures (1×1 stand-ins without a map: a cleared shadow map and a transparent
  RGBA) on their own sampler slots. Per tile, `sunMatrix` and `occlusionMatrix` (light or uv × `tileToMercator`) in
  `FillExtrusionDrawableUBO` (now 320 B, with the roof-colour and facade interpolations and the z14 wall grid,
  `shading::wallGrid`) and `TerrainDrawableUBO` (240 B).

**Casting** (`RenderFillExtrusionLayer`): while the shading is set and the layer casts (no pattern), each tile gets cast
drawables in three plain groups the orchestrator does not draw — sun, occlusion, lit — sharing the bucket's vertices
and paint attributes (`base`, `height`, `facade_style`, `facade_seed`). `ShadingCastShader` draws the bucket's
triangles; on Metal, whose walls are instanced, `ShadingCastInstancedShader` draws the walls into the sun's map too.
They stand on the bucket's ground buffer as the extrusions do, without the basement (see [Building ground](#building-ground)), and drop a negative height off clip. Rebuilt per
tile when its bucket changes, and after `removeAllDrawables` (the Android emulator's mitigation).

**Light pools** (`src/mln/renderer/light_pools.{hpp,cpp}`, the web's `LightPools` in `lamp-light.ts`): soft discs of
light, 7 floats each (centre in the frame drawn in, radius, linear colour), one instanced quad per disc.
`LightPoolShader` (`shaders/light_pool.*.glsl`; MSL in `mtl/shading.hpp`), `LightPoolUBO` (128 B: matrix, the centres'
local turn as three padded columns, radius scale, billboard). On the ground the quad is laid at z 0 of the frame
(`centre.xy + corner × radius × scale`); with a billboard (clip units a mercator unit spans across and up,
`billboardScale`: `512 × 2^zoom / tan(fov / 2)`, × height / width across) it faces the camera
(`clip.xy += corner × radius × scale × billboard`). The colour is `rgb × (1 − |corner|)²` with alpha 0, added
(`ColorMode::additive`); a pool drawn into the lamplight ignores depth, a glow in the main pass tests depth without
writing it. `groundShare(raised) = 1 − smoothstep(1, 4, raised)`: what reaches the ground from a lamp on a deck or
lawn. Casters draw their pools from `drawLights` in their own plain layer group, through the lights' overhead matrix
(on Metal its z halved and lifted, as the casts are).

**Shaders.** GLSL: `_shading_ubo.glsl`, `_shading.glsl` (`sun_shade`, `ground_occlusion`, `lamp_light`, `ground_shade`),
`_facade.glsl` (the facades, in highp), pulled into shaders by `#include "file"`, which `generate_shader_code.mjs` and
`check-glsl-ubo.mjs` now inline; `shading_cast`, `shading_blur`, `shading_ground`; the `SHADING` branch of
`fill_extrusion` (a uniform flag, not a define: Native picks shader variants by data-driven properties only) and the
terrain's. MSL: `mtl/shading.hpp` (the same functions, `MLN_SHADING_MSL_PRELUDE`), the roof and wall extrusion shaders
(`shade_extrusion`, `shade_extrusion_fragment`) and the terrain. Formulas, constants and taps are the web's.

**Backends.** `gfx::Context::createShadowMapTexture`: GL, a depth-only framebuffer over a `DEPTH_COMPONENT32F` texture
with `COMPARE_REF_TO_TEXTURE`/`LEQUAL`; Metal, a `Depth32Float` texture kept after the pass and sampled with a
`LessEqual` comparison sampler, beside a memoryless colour attachment. `Drawable::setDepthBias` (GL `polygonOffset`,
Metal `setDepthBias`). Metal draws its offscreen maps upright, so receivers and the blur read them at (u, 1 − v); the
casts' clip z is halved and lifted to Metal's [0, 1], which receivers compare as GL's `z · 0.5 + 0.5`. On GL each sampler now sits
on the texture unit of its texture id, set once at link (`ShaderProgramGL::create`) and used by `DrawableGL::bindTextures`
(it used to number the bound textures from 0, and an unbound sampler stayed on unit 0): a sampler left unbound — the
extrusion's DEM without terrain — then shared unit 0 with the shadow sampler, and OpenGL ES refuses a draw whose
samplers of two types share a unit, so no extrusion was drawn. `Texture2D::unbind` no longer resets the sampler to unit
0, and a sampler the compiler dropped is skipped rather than asserted on (the line shader's `u_dem` in some variants).

**Differences from GL JS.**
- Decks and tunnels neither cast nor receive yet (decks P9); objects and landmarks do, through `ShadingCaster`, lamps
  included. The deck relief is done.
- No pitch-dependent visibility function; `visibilityPitchRamp` covers the app's use. `fill-extrusion-translate` is
  not applied to the receivers' shading coordinates.
- Vulkan and WebGPU have no shadow-map target; the shading stays off there.

**Tests.** Unit: `SunLight.*` (the web's `sun_light.test.ts`), `ShadingFrame.*` (ground fade, pitch ramp, occlusion
radius, steady overhead region, blur level, sun reach, z14 wall grid, the web's `changesOverTileZoom` cases),
`Shading.*` (a casting layer shadows the ground and turning it off clears it; a camera move inside the steady regions
draws no map again, a moved sun does; nothing below `minZoom` or at visibility 0); iOS `MLNMapViewShadingTests`;
Android `MapLibreMapTest.testSetShadingForwardsAndReadsBack`. Render tests, macOS Metal and the Android emulator:
`shading/{sun-shadows, ground-occlusion, defaults, walls, facades, lamplight, pitch-ramp, below-min-zoom, terrain}`,
GeoJSON buildings (source maxzoom 14, so no building straddles a tile edge, where the engines' walls differ), their
`expected.png` rendered by the web fork's own `Map.setShading` (and the web app's facade shader) in headless Chromium:
`node scripts/parchment/render-web-reference.mjs --bundle scripts/parchment/reference/shading.ts <tests>`. The web has
no render tests for the shading. Seven allow 0.1% for extrusion edge pixels (Metal 0.01–0.08%, the emulator's GL
0.02%); `lamplight` allows 2.5% because which buildings are lit turns on the web's float hash of their seed, which
SwiftShader rounds to one building fewer (1.9%; Metal 0.08%); `terrain` allows 8.5% for the building heights above
(the same view with the shading off already differs by 2.2%). All pass on the macOS Metal runner and on the Android
emulator (`render-test/android`, `assembleOpenglDebug`), with the relief, deck and tunnel tests.

**Engine renders.** `mbgl-render --shading <file.json>` sets the shading; the production style at Lower Manhattan by
day and by night (`/tmp/parchment-native/engine/shading-{day,night}-metal.png`) match the web's
(`/tmp/parchment-ref/render.mjs shading-day shading-night`) in the shading, with the options and light the web app
computes for that moment.

### 3D objects

Step B9 of Parchment's `docs/native/features/04-basemap-engine.md`. The web app draws its 3D objects as one custom
layer (`web/src/lib/map-objects/object-layer.ts`); native draws them with engine layers fed by the same sources. The
behaviour is the web's; unit tests compare the kinds against the web's own code run with bun, and the render tests'
`expected.png` are the web's `ObjectLayer` on the web fork (`scripts/parchment/reference/objects.ts`).

**APIs.**

| | Core | iOS | Android |
|---|---|---|---|
| Objects | `Map::setObjects(std::optional<ObjectOptions>)`, `getObjects()` | `MLNMapView.objects` (`MLNObjectOptions`, `nil` = off) | `MapLibreMap.setObjects(@Nullable ObjectOptions)`, `getObjects()` |

`ObjectOptions` (`include/mln/map/objects.hpp`): `models` (the model pack's bytes), `detailSourceID` (`detail`),
`furnitureSourceID` (`furniture`), `basemapSourceID` (`openmaptiles`), `beforeLayerID` (empty: the
[object anchor](#object-anchor), else the first symbol layer), `dark`, `seasons` and `year` (0-1 from January 1st in
the north, the web's `yearAt(day, latitude)`; read only with `seasons`), `opacity`, `reducedMotion` (`MLNObjectOptions.reducesMotion`,
Android `withReducedMotion`). The render tests take `["setObjects", {"models": "local://models/objects.pack",
"reducedMotion" (default true), ...} | null]`. A pack that cannot be read throws
`std::runtime_error` from `setObjects` (the platforms log it) and leaves the objects as they were.

**Assets.** The apps bundle the web's model pack, `web/public/models/objects.<hash>.pack` (the file
`web/src/lib/map-objects/model-pack.json` names: a little-endian `uint32` index length, a JSON index of
`name → [offset, length]`, then the GLB files end to end; about 1.9 MB), and hand its bytes over once:
`MLNObjectOptions(models: data)` on iOS, `ObjectOptions(bytes)` on Android. The engine parses it once per pack
(`objects::ModelLibrary`, `glb.cpp`: node transforms, `POSITION`, `NORMAL`, indices, material name and base colour)
and keeps it while options keep pointing at the same bytes; setting the other options again reuses it. The apps
follow the web's gate: objects on with the `objects3d` setting, `dark` with the night flavour, `seasons`/`year` with
the plants setting, `opacity` with the surface opacity (the indoor basement).

**What the apps must call:** set `reducedMotion` from the system's reduce-motion setting (iOS
`UIAccessibility.isReduceMotionEnabled`, Android's animator duration scale of 0), as the web reads
`prefers-reduced-motion`; and set it again when that changes. Nothing else: the lamplight, lamp pools and glows come
from the shading the apps already set, and the lawns from the landmarks.

**Layers** (`src/mln/map/objects_controller.cpp`, from `Map::Impl::onUpdate`): one `parchment-objects` layer
(`style::ObjectLayer`, core-only on darwin and Android, peers as `MLNStyleLayer`/`EngineLayer`) per source the style
has, added in this order before the anchor: `parchment-objects-furniture`, `-basemap`, `-detail`. They share an
`objects::ObjectScene`: every layer publishes its drawn tiles there (each unless its children cover it, in GL JS's
`compareTileId` order: the zoom it is drawn at, then south to north, east to west), and the last one, which updates
last, gathers over all of them and draws. Min zooms: furniture 17, the others 14 (the woods read the detail bundle
from there). While any draws, the flat `Trees`, `Tree rows` and `Street furniture` layers are muted (B5), as the
web's `OBJECT_FLAT_LAYERS`. Objects stand aside while the map is a globe.

**Specs** (`src/mln/objects/object_specs.cpp`, the web's `OBJECT_SPECS` in its order):
- *Per tile, on the worker* (`ObjectBucket`): street trees (`street_trees`, 14.5), tree rows (`tree_rows`, 14.5, a
  tree every 9 m), furniture (`street_furniture`, 17), sport props (`sport_pitches`, 16), road fixtures (`road_glyphs`,
  17, budget 2000). A feature the web reads once (`feature.id ?? props.id`) is taken from the first tile in the web's
  order that holds it. A lone street tree is seeded `<id>#0`, as the web layer hands `toInstance` the index.
- *Over every drawn tile and source, on the render thread* (`gatherSpecs`; the bucket keeps a clone of its tile's
  data): golf flags (`golf_features`, 17, on each pin or in the middle of a green without one), woods (basemap
  `landcover` class `wood`, 14, with genus and leaf type from the detail bundle's `woods` by feature id), lines
  (`object_lines`, 16, budget 8000; power lines rejoined across tiles, `lines.cpp`), planted areas (`object_areas`, 16:
  scrub, shrubbery, flower beds, lone shrubs), solar rows (`object_areas` kind `solar`, 17, budget 5000).
- *Planting* (`planting.cpp`, the web's `planting.ts`): the world-anchored jittered grid, exclusions (ways by class
  clearance, buildings, water, open landuse, solar areas, pitch surfaces, parking), interior cells, the distance
  falloff by screen spacing with the dithered lattice and half-level hysteresis between gathers, block strides, and
  the sparse planting below z15. The camera is the web's `plantingCamera`; the view is GL JS's `getBounds` (the top
  clamped at its horizon) padded by 0.35.
- *Overzoom:* above a tile's own zoom GL JS reads it cut into the drawn zoom's tiles with a 128-unit buffer
  (`sliceVectorTileLayer`); lines and plantings are cut the same way (`SourceFeature::pieces`, GL JS's
  `clipGeometry`), at the zoom Native draws the tile.
- *Gathered again* when any source's drawn tiles or the terrain change, or the view moves a tenth of its span, zooms a
  quarter level, or turns (5° of pitch, 10° of bearing); arranged again (near and far models, budgets) when it moves a
  quarter of the near limit.

**Drawing** (`RenderObjectLayer`, `is3D`, translucent pass): placed objects are stood on the terrain
(`TerrainElevationIndex`, then the DEM; lines and solar rows on the plane through their ends, `groundPlane`), batched
per model about an origin at the view's centre (the far variant past 850 ground px, all far below z17; deciduous
models swap to their bare branches by the season's leaf) and drawn one instanced call per model part:
- *Buffers:* per part an interleaved `ObjectVertex` (position, normal) and 16-bit indices; per batch an
  `ObjectInstanceVertex` (offset, shape: height, lateral scale, heading, stretch; look: shade, tint; slope; life).
  GL takes the per-instance attributes through `ShaderInfo::instanceAttributes` (divisor 1).
- *Shader* `ObjectShader` (`shaders/object.*.glsl`, `include/mln/shaders/mtl/object.hpp`), the web's `VS`/`FS`: the
  glTF Y-up swap, heading, stretch and slope, half-Lambert sun weighted toward sky light (0.85 for foliage, 0.65
  else), crown underside darkening, the season ramps texture (`u_ramps`, 6 stops × 48 steps per leafy role, RGBA32F)
  with each plant's phase, leaf thinning by clump noise (per pixel for sheer parts), and the sun's shadow
  (`sun_shade` from `_shading.glsl`, eased by facing) mixed toward the shading's shadow colour at its ground alpha.
  `ObjectPropsUBO` (256 B: matrix, sun matrix, light uv, light, clock, shadow, flags), `ObjectDrawableUBO` (64 B:
  colour and ramp row, alternate colour and sheer, occlusion, flutter), the shading's `ShadingUBO`; textures ramps
  (0) and the sun map (1).
- *State:* back faces culled, clockwise front faces (the web's `FRONT_FACE`), only for models the pack marks solid;
  depth from the 3D layers' group state, with the extrusions' projection (near-clipped off terrain, the clip z
  remapped to [0, 1] on terrain only), so buildings and trees hide each other. Below opacity 1 the depth is read
  only and the colour premultiplied.

**Lamplight** (the web's `lampLight`, `LAMPS`, `drawLights`, `lampLights`). Objects are lit by the shading's lamplight:
the vertex shader hands the fragment the lamplight's uv at the object's ground point (`ObjectPropsUBO.light_uv`, the
lights' uv about the layer's origin), its height over that point in metres (`(world.z − offset.z) / clock.w`) and
`base × shade + 0.06`; the fragment adds `lit_base × (light.rgb × strength + spill × light.a) × edge fade × exp(−height
/ 6)` (texture `u_lights`, `idObjectLightsTexture`), then a part whose role is `lamp` is drawn in its own colour while
the lamplight is on (`crown.w`, gated by `ShadingUBO.light.a > 0`: the web's `u_lamp` with `night = strength > 0`).
Per arrangement every `street-lamp` (its far model too) throws a pool, `(x, y, 0)` about the origin, radius 12 m,
colour `[0.5, 0.36, 0.19] × groundShare(raised)`, drawn into the lamplight (`drawLights`), and a glow round its head at
`z + model height × 0.93 × instance height`, radius 0.9 m, colour × 0.6, drawn in the main pass after the objects
while the lamplight is on and the objects are solid (see [Light pools](#shading)). The glow shares the objects' 3D
depth, read only.

**Growth** (the web's `births.ts`, `birth`, `leaving`). The growing specs (`ObjectSpec::grows`: street trees, tree rows,
woods, planted areas) key each plant by where it stands (`round(x × 2^26) × 2^26 + round(y × 2^26)`) in a
`objects::Births` per spec (`src/mln/objects/births.cpp`): a plant met for the first time is born at
`now + min(distance from the centre / (0.6 × the view's larger side), 1) × 0.25 + tint × 0.08` s on the layer's clock
(seconds since the layer was made, `ObjectPropsUBO.clock.y`), one standing keeps its birth, one caught leaving grows
back from what is left, and a spec out of its zoom range forgets every plant. A plant the last gather had and this one
lost lingers while in view for 1.5 s (a tile swap may bring it back), then shrinks for 0.45 s (`died`); one off screen is
dropped. The instance's `a_life` holds birth and death, which the shader's `growth` reads (unchanged). While a plant
grows or shrinks, or a lost one waits, the layer asks for every frame (`setInvalidate`, from the orchestrator, as the
landmarks); the wait ends with a fresh gather. With `reducedMotion`, and in still images and snapshots
(`MapMode::Static`/`Tile`), every plant is born long ago and leaves at once.

**Flag flutter** (the web's `startFlutter`, `flutterGain`, `FLUTTER`). A part whose role flutters (`pennant`, amplitude
0.035 of the model's height; none on `-far` models) carries its amplitude, held x and run in `ObjectDrawableUBO.flutter`
(`flutterOf`); the shader's wave is unchanged: `m.z += amplitude × along × sin(6 × clock.x − 5 × along + 7 × heading)`
with `along = clamp((x − held) / run, 0, 1)`. `objects::Flutter` (`src/mln/objects/flutter.cpp`) runs it: a camera
move stops it and arms the next settle; the first still frame with the pitch at 30° or more (the web's
`GOLF_FLAG_MIN_PITCH`) and a fluttering object's anchor on screen starts 3 s of waving, its gain eased in over 0.6 s and
out over the last 1 s (`t² (3 − 2t)`), and it does not start again until the camera moves. The web starts on `idle`; a
moving frame with a flag on screen asks for one more frame so the layer sees the map has settled. Frames are asked
for only while it waves (`clock.x` is the layer's clock wrapped at 1200π s, a whole number of `sin(6t)` periods), and
the drawables' uniforms are rewritten only when the gain changes. `reducedMotion`, still images and snapshots stop it,
so the apps' existing reduce-motion setting already holds the flags still. Tests: `Flutter.*` (`test/objects/`).

**Lawns** (the web's `landmarkAt` → `LandmarkLayer.standOn`). An object without a length that stands where a drawn
landmark lays down a lawn or walkway stands on the highest of them (`landmarks::GroundSurfaces::standOn`, which the
landmark layer publishes through `PaintParameters::landmarkGround`), `raised` by its height over the terrain; a lamp
there throws `groundShare(raised)` of its pool. The objects are placed again when what the landmarks lay down changes.

**Shadows.** `ShadingCaster` (`render_shading.hpp`) lets layers other than extrusions cast: the shading collects
every object layer, folds its key (a version bumped per arrangement, and the origin) into the sun and occlusion
keys, draws its casts when a map is redrawn, and hands it the frame (`receive`: the sun matrix about its origin, the
sun map, the shading UBO) before the tweakers run. The casts use `ObjectCastShader` (`object_cast.*`, the web's
`SUN_VS`: no light, flutter or growth) with `ObjectCastUBO` (the map's matrix about the origin; z halved and lifted
off GL), the far variant unless the batch is stretched, sheer parts left out, and only batches whose tallest object
reaches two sun texels (sun) or 2.5 m (occlusion); the sun pass takes the extrusions' depth bias. With objects but no
casting extrusions the flat ground is not shaded, as on the web; the objects still shade each other.

**Differences from the web.**
- Above the source's maxzoom GL JS picks the overzoomed tiles' zoom from its pitched cover (19 near the camera at z18
  pitched 60°); native cuts at the zoom it draws the tile (18). Catenary masts and span shades, measured from each
  piece, then differ near the camera (`objects/lines`, allowed 0.3%). A tree row is read from the first tile piece
  holding it on both, which the web cuts to an overzoomed tile.
- No flag flutter (as the web with reduced motion).
- The lamplight is read per pixel at the object's ground point; the web reads it per vertex.
- A lost plant's wait is counted on the frames' clock, so the map draws every frame for up to 1.5 s after a plant
  leaves; the web sets a timer.
- Decks: objects neither stand on decks (`standOn`) nor keep clear of them.
- In a continuous map the gather runs on a worker (`terrain.42`) and the objects it places appear a few frames after the
  view has moved; still images and snapshots gather on the render thread, as the web's still renders do.

**Render tests** `render-tests/objects/*` (20, Metal): street, park, park in autumn, dark, terrain, below min zoom,
sports, golf, woods, woods from z15.2, garden, solar, lines, power, street and woods with the light flavour's
shading, `dark-lamplight` (the street at night with the dark flavour's shading: lamps lit, their pools and glows, the
objects lit by them; 0.03%), `street-motion` (motion allowed, a still image still whole), and `shadows-no-buildings`
and `lamplight-no-buildings` (the shading set with no building layer: as on the web, nothing is laid on the flat
ground, since flat ground is shaded only under a casting fill-extrusion layer; the objects still shade and light each
other, and terrain is shaded as it is drawn). `landmarks/lawn-objects`
covers the lawns. Fixtures: `bun scripts/parchment/object-fixtures.ts` writes the tiles, the pack and `cache-style.db`; the
references: `node scripts/parchment/render-web-reference.mjs --bundle scripts/parchment/reference/objects.ts <tests>`.
Unit tests `Object*` (`test/objects/`), `ObjectBirths.*` (the web's `births.test.ts`). Android rendering is unverified
on a device.

**Planned: planting on the GPU.** Deferred after `terrain.43`. Originally motivated when CPU regathering ran on the
render thread and pushed Charlotte z17 p90 map-thread allocations from 5k to 36k; with worker gathers (`terrain.42`),
zero-copy `place`, unchanged-placement `restand` skips, and exclusions scoped to tiles overlapping planted areas
(`terrain.43`), p90 map-thread allocations are down to ~6k on Charlotte and ~5.5k on NYC Midtown (~1.9–2.5 ms CPU)
without paying the 2–3× degenerate vertex-shader GPU cost below. Keeping the design notes in case a denser scene ever
needs it:
- *Per tile, once.* A worker plants each planted spec's polygons over the tile at full density (stride 1, no view
  bounds), with the exclusions, and stands each plant on the ground (the height index; again only when the tile's
  ground signature changes, as `FillExtrusionBucket::updateGround` does). Each plant keeps its cell's lattice level
  (`latticeLevel(i, j)`), its dither (`cellHash(i, j, 10)`), interior and its cell size. Instances are written into one
  buffer per tile and model, **sorted by lattice level, highest first**, so that the plants a coarser planting keeps are
  a prefix of the buffer.
- *Per frame, on the CPU: only counts.* For each tile and model, the lowest level any point of the tile can need
  (`plantingLevel` at the tile's point nearest the camera and nearest the centre, less the dither's half and the
  hysteresis, as `strideOf` does per block today) picks the prefix to draw: one instanced draw with that instance count.
  Nothing is re-uploaded while the camera moves.
- *Per instance, in the vertex shader.* The exact keep test, `latticeLevel >= max(floor, floor(level + (dither − 0.5) ×
  dither range))`, with `level` from the web's `screenSpacing`/`falloff`/`near` formulas on the camera uniforms
  (focal, altitude, spacing, centre, reach); a dropped plant collapses to a degenerate position. The near/far model
  swap at 850 ground px is the same test on two models' buffers (each instance in both, each culling the other's
  range). `PlantedPlace::sparse` and `level`, which `forestTree` and `areaObject` read, come from the same `level`.
- *Growth and fade.* A plant's birth is the frame its keep test first passes, which the shader cannot remember;
  instead it grows over a band of `level` (the keep threshold eased over a quarter level), so thinning and filling
  fade rather than pop, and new tiles grow in from the tile's arrival time and each plant's distance, as `Births`
  staggers them now. Reduced motion and still images skip both.
- *What stays on the CPU.* Point specs (street trees, furniture, golf, lines, solar rows) are per tile already and
  cheap; their budgets (nearest N to the centre) would become a per-tile distance sort with a prefix count, as above.
  The hysteresis between gathers has no GPU equivalent; a static render does not use it, so the render tests' images
  should not move.
- *Cost.* Instances drawn as degenerates still run every vertex of their model, so the prefix must stay close to what
  is kept. Measured on the Charlotte path (pitch 60, the planted specs, per gather): at z15 5,000 cells at full density,
  3,900 in the per-tile prefix, 2,900 in a per-block prefix (the planting's 16-cell blocks) and 1,900 kept (2.0× per
  tile, 1.5× per block); at z16 3,600 / 1,600 / 1,150 / 560 (2.9×, 2.1×); at z17 650 / 580 / 550 / 215 (2.7×, 2.5×).
  "Kept" counts only what the view's padded bounds keep, so part of the ratio is tile area out of view. A few thousand
  low-polygon instances at 2–3× is a small vertex load on any phone GPU; per-block counts are worth it only if NYC's
  scenes show far larger counts. GL ES 3.0 has no compute or indirect draws, so the counts stay on the CPU.

**Wakes off the render thread** (`terrain.45`). The objects, landmarks and decks ask for a frame from timers and
loader replies through `RenderOrchestrator::layerWake()`. Off Android it posts `RendererObserver::onInvalidate` to the
render thread's own `Scheduler` (the main RunLoop on iOS), since the frontend runs `Map::Impl::onUpdate` and the
camera's transitions in that call, and `MLNMapView`'s delegate must hear `regionIsChanging` on the main thread. The
object layer's leave wake times on a `util::Timer` where the thread has a RunLoop, and on `OffLoopWakeQueue` (one shared
thread) only on Android's render thread, which has none (a `RunLoop` cast there livelocked). `terrain.44` used the
queue everywhere, so on iOS its thread called the delegate and Swift's main-actor check aborted the app.

### 3D landmarks

Step B9 of Parchment's `docs/native/features/04-basemap-engine.md`. The web app draws its landmarks as one custom layer
(`web/src/lib/map-objects/landmarks/landmark-layer.ts`, wired by `applyLandmarks` in `maplibre-strategy.ts`); native
draws them with engine layers fed by the same tiles. The behaviour is the web's; unit tests hold the port to the web's
own code run on the render tests' models, and the render tests' `expected.png` are the web's `LandmarkLayer` on the web
fork (`scripts/parchment/reference/landmarks.ts`).

**APIs.**

| | Core | iOS | Android |
|---|---|---|---|
| Landmarks | `Map::setLandmarks(std::optional<LandmarkOptions>)`, `getLandmarks()` | `MLNMapView.landmarks` (`MLNLandmarkOptions`, `nil` = off) | `MapLibreMap.setLandmarks(@Nullable LandmarkOptions)`, `getLandmarks()` (JNI `nativeSetLandmarks`) |
| Model credits | `Map::getLandmarkCredits()`; `MapObserver::onLandmarkCreditsChanged(credits)` | `MLNMapView.landmarkCredits`; listed in the attribution sheet | `MapLibreMap.getLandmarkCredits()` (JNI `nativeGetLandmarkCredits`); listed in the attribution dialog |

`LandmarkOptions` (`include/mln/map/landmarks.hpp`): `sourceID` and `sourceLayer` (`landmarks`), `modelURL` (`{file}`
for the model's name; empty: beside the source's tiles, `<tile URL up to /{z}>/models/{file}`, as Barrelman serves
them), `beforeLayerID` (empty: the [object anchor](#object-anchor), else the first symbol layer), `dark`, `surfaces`
(the map's colours for a model's `foliage*`, `bark*`, `grass*`, `path*` and `path-casing*` materials; the flavor's
defaults, the web's `landmarkFlavor(flavor)` without an object palette, when unset), `opacity`, `reducedMotion` and
`indoorBuildings` (OSM refs whose floor plan shows; a landmark replacing one steps aside). The render tests take
`["setLandmarks", {"modelURL": "local://models/landmarks/{file}", "dark", "opacity", "reducedMotion" (default true),
...} | null]`.

**What the apps must call** (the web's `applyLandmarks`, `landmarkFlavor`, `hideReplacedBuildings`):
- With the objects setting on and the style holding the `landmarks` source, set the landmarks; `nil`/null otherwise.
  `dark` with the night flavour, `opacity` with the buildings' opacity (the indoor basement fade), `reducedMotion` with
  the system's reduce-motion setting, `indoorBuildings` with the floor plans shown, and `surfaces` with the web's
  `landmarkFlavor(flavor, style, objectPalette, grass).surfaces` (its grass and path from the theme, its foliage and
  bark from the object palette).
- The style hides what a landmark replaces, as the web's style does: every `fill-extrusion`, `fill` and `line` layer
  on the `building`, `buildings_3d` and `coaster_tracks` source-layers wraps its height, opacity or width in the web's
  `hidingReplaced` (feature state `replaced` or `inside` gives -1, 0 or 0). The map sets and clears `replaced` itself;
  the apps no longer call `setFeatureState` for it. `buildings_3d` needs its `promoteId: {"buildings_3d": "id"}`.
- Models are fetched through the map's FileSource (`Resource::Unknown`), so the apps' resource transform and auth
  apply, and they are cached like tiles. Nothing is bundled: Barrelman's catalog holds thousands of content-addressed
  models, and a model is fetched only when its landmark comes into view.
- Nothing for the credits: the SDKs' attribution UI lists them (see Credits). An app with its own attribution UI reads
  `landmarkCredits` / `getLandmarkCredits()` and shows each while it is non-empty.

**Layers** (`src/mln/map/landmarks_controller.cpp`, from `Map::Impl::onUpdate`): `parchment-landmarks` on the
placements, and before it one `parchment-landmarks-buildings-<n>` per source and source-layer the style draws
`building` or `buildings_3d` from (the web's `buildingSources`). All are `style::LandmarkLayer` (core-only on darwin
and Android). The building layers' buckets keep their tile's data and publish it to a shared `LandmarkScene`; the
placements' buckets parse the tile's points on the worker (`parseLandmark`: Barrelman's properties, the model name
checked against `^[a-z0-9]+(-[a-z0-9]+)*\.[0-9a-f]{12}\.glb$` before it becomes a URL). Landmarks stand aside on the
globe.

**Gathering** (`RenderLandmarkLayer`, render thread): the placements of the drawn tiles, by id; minzoom and detail zoom
with the web's 0.3 hysteresis; a landmark whose tile is between loads is kept while within half a screen of the view.
Each model is fetched once, parsed on the background scheduler (`parseGlb` with animation, `groundContacts`,
`standingSurface`, `planCoverage` at the rest pose, `neonHalos`, `batchPrimitives`, its textures decoded and
unpremultiplied) and uploaded in the next frame. Models no placement wants are dropped after ten minutes, or sooner
past 48 (the web's eviction). A model that will not load leaves its building standing and is not asked for again.

**Replacing** (`findContained`, `report`): the web's footprint test (`insideFootprint` against the coverage grid,
judged per id across every loaded piece, kept between gathers by tile, as is each tile's list of building keys
(`Judgement::keys`, `terrain.42`), so a pan reads the features only of tiles new to it or near a landmark), then the
report: OSM refs of every placement
whose model has parsed plus the refs and basemap ids found inside, held up to 1.5 s while the view's models load. The
hold runs on the frames' clock: while it lasts each frame asks for the next, as no `util::Timer` can run on Android's
render thread, whose scheduler is the `MapRenderer` rather than a `RunLoop`.
The difference from the last report becomes feature-state changes (`replaced` set or removed) in every replaceable
source-layer the style draws (refs; basemap `building` takes only the ids found by footprint), which the orchestrator
applies at the start of the next frame, before the sources update, so their tiles draw it that frame. A landmark layer
removed (the landmarks turned off) gives back every building it replaced (`releaseStates`) before it goes.
`SourceFeatureState::removeState` takes a key off every feature named in one frame: upstream's test
(`!contains(layer) && !contains(feature)`) dropped all but the first feature of a source-layer, so a landmark that
replaced several buildings left all but one of them hidden after it went. A model
arriving between frames settles its replacement in its reply, so a still image waits for the buildings to go
(`RenderOrchestrator::isLoaded` asks the layer: no model loading, no change waiting; the renderer asks again after
the layers update, `landmarksLoaded`, since a newly arrived tile's placements only ask for their models there).

**Ground fill** (the web's `fill`, `knownGround`, `drawnGround`, `carveFills`). Under terrain the layer reads the DEM's
own heights at one zoom (`terrain::GroundSampler` over the terrain source's tileset through the FileSource, zoom
`min(maxzoom, 15)`, five zooms down, 24 tiles) and keeps each placement's built ground once every contact has loaded
(`knownGround`: `modelGround` of the bare heights). A landmark built flat (not following the DEM) and not raised gets
`terrain::groundFill` of its plan coverage (`fillCarving`, the terrain carver's owner `landmarks`, rank 0, so a tunnel is
cut into filled ground), worked out before it is placed. The carver keeps every drawn landmark's fill and the 64 most
recent of those that left. Placing reads the drawn ground brought down to the fill where the tiles are not filled yet,
the bare ground for `groundModel`'s `raw`, and the unfilled ground for the contacts. A sampler tile arriving gathers again.
Still images wait for the fills (`isLoaded(updated)`, asked after the layers update, since in still mode no layer
updates until the map is loaded).

**Lights** (the web's `landmark-lights.ts`, `drawLights`, `drawLampGlows`). Each model's bulbs are its lamp vertices
(not on a moving node) averaged per 2 m cell, in the order the cells are met. At night a lamp on a post (`y` < 18 m)
throws a pool of 10 m, colour `[0.5, 0.36, 0.19] × min(1, (18 − y) / 8)`, and each lit sign one of
`clamp(half width + 4 + 0.6 × height, 6, 45)` m, colour `color^2.2 × 0.5 × strength × min(1, width / 3) / (1 +
(height / 12)²)` (left out under 0.03), at most 512; they are drawn into the lamplight through the placement's anchor
and turn (`drawLights`). Each bulb glows, 1.6 m, `[0.16, 0.115, 0.06]`, at most 4,096, facing the camera after the
models with the door glows and halos, scaled by the placement's scale. See [Light pools](#shading).

**Lingering** (the web's `leave`). A placement the gather no longer finds, whose model had loaded, keeps being drawn
(not reported, so its buildings come back) until 150 ms after it left, when the web first looks whether the building
sources are laid out again; the buildings come back by feature state in the next frame, so they are. Its fill is kept
meanwhile. Counted on the frames' clock.

**Lawns.** The drawing layer publishes the lawns and walkways of the models drawn (the detail model's once it is on the
GPU, else the low one's) and their origins to `PaintParameters::landmarkGround` when they change, for the objects to
stand on (see [3D objects](#3d-objects)); a layer removed takes them away.

**Drawing**: one drawable per placement and batch (a batch's vertices cut into runs a 16-bit index reaches), in the
translucent pass with the 3D layers' depth and the extrusions' projection, each a placement's matrix composed in
double (`anchorMatrix`: clip from the anchor's metres east, south and up). Shaders `landmark`, `landmark_cast`,
`landmark_glow` (GLSL in `shaders/`, MSL in `include/mln/shaders/mtl/landmark.hpp`), the web's `DRAW_VS`/`DRAW_FS`,
`SUN_DEPTH_FS`/`SEED_FS`, `GLOW_VS`/`GLOW_FS` and `HALO_VS`/`HALO_FS`: the extrusion lighting against the style light
with the sky term, the palette pull (`harmony`, `lift`, `tone` by kind), the map's surface colours with their noise,
the alpha mask with its mip-level boost, painted facades and window glass through the built-in facades
(`_facade.glsl`, lit share 2.5, curtain over 36 m), wires faded by pixel coverage, the buildings' foot band, the sun's
shadow, the lamplight (with the web's height falloff), floodlit crowns over 120 m and `_FLOODLIGHT` stone, emission
in linear light, lamps drawn lit at night only, neon glowing in its own colour. Opaque batches cull back faces with
counter-clockwise fronts (single-sided) or none (double-sided); glass after every opaque model, farthest first, its
far side then its near side, reading depth only; door glows and sign halos after both, additive. `LandmarkPropsUBO`
(48 B: light, flavor, foliage alt), `LandmarkDrawableUBO` (1,168 B: matrices, local and normal turn, footprint,
eye and height, the 7 × 7 ground, placement, look, palette, draw flags, and the batch's 16 colours and emissions),
`LandmarkGlowUBO` (144 B); the shading's `ShadingUBO`, or the layer's own carrying the flavor's facades when the map
has no shading. Moving parts are drawn through their node's pose each frame (`poseGlb`), and the map asks for frames
only while one is on screen.

**Credits** (the web's `onAttribution` / `creditLandmarks`): a model's licence may ask for a credit while it is drawn,
which Barrelman sends as the placement's `attribution` (trimmed; blank is none). Each `report` lists the credits of the
placements whose model has parsed, each once and sorted by code unit (`landmarks::creditList`, the web's
`[...new Set(...)].sort()`), held with the replacements while the view's models load. `RenderOrchestrator::updateLayers`
gathers them from the landmark layers drawn and, when the list changes, reports
`RendererObserver::onLandmarkCreditsChanged` (forwarded to the map thread by the Android frontend and the snapshotter,
like the decks); the map keeps them for `Map::getLandmarkCredits()` and tells `MapObserver::onLandmarkCreditsChanged`.
Turning landmarks off, or a style without the source, empties them. The web puts them in the landmark source's
attribution, joined by ` · `; native leaves the sources alone, since both SDKs keep only linked text from a source's
attribution HTML (Android's `AttributionParser` drops plain text), and appends them to the attribution UI instead:
iOS adds an action per credit, as written (not title-cased) and with no link, after the sources' in `MLNMapView`'s attribution sheet;
Android's `AttributionDialogManager` adds an `Attribution(credit, "")` per credit, which does nothing when tapped.
Snapshots (`MLNMapSnapshotter`, Android `MapSnapshotter`) do not draw them.

**Shadows**: a `ShadingCaster`, as the objects are: every opaque batch into the sun's depth (bias 1.5, 2; masks cut;
lamps left out) and into the occlusion as the web's seed (`1 - smoothstep(6, 20, metres above the ground)`, blended
by `Max`, a blend equation added to `gfx::ColorMode` for it on GL, Metal, Vulkan and WebGPU). Its key folds in the
placements and models, and the pose every 66 ms while something moves. Landmarks receive the sun, the occlusion band
and the lamplight through `receive`.

**`promoteId`**: vector sources read the style's `promoteId` (a string, or an object by source-layer;
`SourceOptions::promoteId`, `Tileset::promoteId`), and `VectorMVTTileFeature::getID` returns that property when it
is a string or a number, as GL JS does. Feature states, queries and the landmarks' `buildings_3d` matching key on it.
Only for inline tilesets; a TileJSON-URL source ignores it, and GeoJSON sources still do not read it (the upstream
`feature-state/promote-id*` tests stay ignored).

**Differences from the web.**
- The ground fill runs on the render thread in one call, where the web steps it between frames.
- Lingering lasts 150 ms: the web's first look, which here always finds the buildings laid out.
- Textures are decoded premultiplied by the platform and unpremultiplied, so a texel with alpha 0 loses its colour;
  only a painted window's panes have that, and the facade draws glass over them.
- Credits are listed in the SDKs' attribution sheet and dialog, not in the source's attribution (see Credits).

**Tests.** Unit `Landmark.*` (`test/landmarks/`): placements as Barrelman writes them, roles and emissions, the credit
list, the credits a still map reports for placements in a tile built in the test (and none once landmarks are off), the
hold while a model loads on a render thread whose scheduler is not a `RunLoop`, every replaced building given back once
landmarks are off, objects standing on the highest lawn (`ObjectsStandOnTheHighestLawn`), and every
render-test model against the web's values (`bun scripts/parchment/landmark-web-values.ts` writes
`test/fixtures/landmarks/web-values.json`: bounds, nodes, animation pose, coverage grid and lookups, ground contacts,
batches, standing surface heights, packed halos, lamp pools and bulb glows, footprint tests, ground grid, placement key, and the web's
`modelGround`/`groundModel`/`elevationGround` cases). Render tests `render-tests/landmarks/*` (12, Metal): replace (a
building replacing its `buildings_3d` by ref and a basemap building by footprint), lattice (alpha mask), glass,
night (neon, lamps, doors, bulb glows), detail, animated, lawns, shadows (with the light flavour's shading), below min
zoom, the Empire State, Chrysler Building and Statue of Liberty, `night-lamplight` (the dark flavour's shading: the
pools of lamps and signs in the lamplight), `terrain-fill` (Nathan's Famous on a DEM whose lidar still holds a block
taller than the model; `python3 scripts/parchment/landmark-terrain-fixture.py`, the reference with the web's own
`TerrainCarver`) and `lawn-objects` (trees on the Museum of the Future's podium; `bun
scripts/parchment/landmark-lawn-fixtures.ts`, `--bundle scripts/parchment/reference/landmark-lawns.ts`, which wires
the two layers as the strategy does). Fixtures: `bun scripts/parchment/landmark-fixtures.ts`; the
references: `node scripts/parchment/render-web-reference.mjs --bundle scripts/parchment/reference/landmarks.ts <tests>`.
Each allows 0.03–0.34% for single pixels along silhouettes and fine parts; `night-lamplight` 0.22% for the roofline
edge of a near-clipped neighbour.
Android rendering is unverified on a device.

### Vehicle puck

Step B9 of Parchment's `docs/native/features/04-basemap-engine.md`. During guidance the web draws the navigation puck
as a 3D vehicle, one custom layer added on top of the style (`web/src/services/guidance/vehicle-layer.ts`, posed each
frame by `composables/guidance/useGuidanceVehicle.ts`). Native draws it from the renderer, outside the style, so a
pose costs a repaint and never a restyle, and a style change does not drop it.

**API.**

| Core | iOS | Android |
|---|---|---|
| `Map::setVehiclePuck(std::optional<VehiclePuck>)`, `getVehiclePuck()` | `MLNMapView.vehiclePuck` (`MLNVehiclePuck`, `nil` = none) | `MapLibreMap.setVehiclePuck(@Nullable VehiclePuck)` |

`VehiclePuck` (`include/mln/map/vehicle_puck.hpp`): `model` (`Hatchback`, `Suv`, `Pickup`, `Bike`), `color` (sRGB,
the web's vehicle colour), `position`, `bearing` (degrees clockwise from north), `elevation` (metres on the terrain's
datum; unset stands it on the drawn ground) and `lift` (metres over the ground when `elevation` is unset). An equal
puck is ignored; a changed one calls `onUpdate` once. iOS: `-initWithModel:color:coordinate:direction:`, `elevation`
(`NSNumber`, `nil` = on the ground), `lift`. Android: `new VehiclePuck(model, @ColorInt color, lat, lng, bearing)`,
`withPose(lat, lng, bearing)`, `withModel`, `withElevation(Double)`, `withLift`; the values are read when it is set,
so one instance can be reused (JNI `nativeSetVehiclePuck`, elevation NaN = on the ground). The render tests take
`["setVehiclePuck", {"model", "color", "position": [lng, lat], "bearing", "elevation", "lift"} | null]`.

**What the apps must call** (the web's `useGuidanceVehicle`):
- While guidance shows a vehicle (the mode's indicator is not `arrow`: `vehicleChoice` and `drawnVehicle` in
  `lib/guidance/vehicle-indicator.ts`, the arrow when 3D models are not allowed), set the puck on each frame the
  guidance engine has a new sample: `model` and `color` from the choice, `position` = the puck's position, `bearing`
  = `sampleFacing()?.bearing ?? puck.bearing`, and `lift` = `deckLiftAt(puck.s)`. Leave `elevation` unset: the engine
  stands it on the terrain at the position, as the web's `groundHeight` does. Set it from the guidance frame clock,
  and skip frames where the pose is unchanged (the engine ignores an equal puck, so no frame is drawn either way).
- Set it to nil/null when guidance ends or the indicator is the arrow.
- Nothing after a style change: the puck is not a style layer.

**Behaviour** (the web's, constant for constant):
- *Models* (`src/mln/vehicle/vehicle_models.cpp`, the web's `vehicle-models.ts`): generated, not shipped. Metres, x
  right, y forward, z up; convex parts with faces turned away from each part's centre; 10 floats a vertex (position,
  normal, colour, paint flag). Lengths and widths: hatchback 4.0 × 1.76, SUV 4.6 × 1.9, pickup 5.3 × 2.0, bike 1.72
  × 0.6. Built once per model.
- *Scale* (`vehicleScale`): the model aims at 64, 68, 72 or 56 CSS px long (hatchback, SUV, pickup, bike), from
  metres per pixel `40075016.686 × cos(lat) / (512 × 2^zoom)`, clamped to 1–10 times life size. The frame's mercator
  units per model metre are `scale / (2π × 6371008.8 × cos(lat))` (the web's mean-radius circumference).
- *Pose*: turned by the bearing, `(x cos + y sin, x sin − y cos)` in mercator (y south), and the normal the same way
  in east/north. With terrain it stands at `getElevationForLatLng(position)` (exaggerated, as drawn) plus `lift`.
  No pitch or roll on slopes, as on the web.
- *Look*: one fixed light, `normalize(−0.35, 0.45, 0.82)`; `colour = base × mix(0.5, 1, mix(sun, sky, 0.45))` with
  `sun = n·light × 0.5 + 0.5`, `sky = n.z × 0.5 + 0.5`, `base = mix(part colour, linear paint, paint flag)`; written
  as `pow(colour, 1/2.2)`, opaque. No day or night variant: the web has none.
- *Shadow*: a quad `1.25 ×` the half width and half length about the puck on its ground plane, alpha `0.34 × (1 −
  smoothstep(0.45, 1, |uv|))`, black.

**Renderer** (`VehiclePuckPass`, `src/mln/renderer/vehicle_puck_pass.{hpp,cpp}`, owned by the orchestrator, updated
after the globe sky, uploaded with it, drawn last in the translucent pass after the globe sky; not on the globe). One
layer group of three drawables of `VehiclePuckShader` (`shaders/vehicle_puck.*.glsl`, MSL in
`include/mln/shaders/mtl/vehicle_puck.hpp`), each with a `VehiclePuckDrawableUBO` (128 B: matrix; frame = cos, sin,
units per metre, shadow flag; linear paint; light; shadow half size), in draw-priority order:
1. *shadow*: the quad, no depth, premultiplied alpha blending;
2. *punch*: the model, colour off, depth `Always` and written, depth range `[1, 1]` of the 3D range. The web clears
   the depth buffer before its model; here the model's silhouette is pushed back to the far end of the 3D range;
3. *model*: depth `LessEqual` and written, unblended, so it shows through bridges and buildings and still hides its
   own far side.

The matrix is the objects': the extrusions' projection (near-clipped off terrain; on terrain the full one, with the
clip z remapped to [0, 1] off GL), scaled by the world size and the centre's metres per unit, translated to the puck
in doubles. The vertices are the mesh, unindexed (16-bit indices 0…n).

**The location puck over 3D.** The web's location and vehicle pucks stand over every 3D layer. On Android the location
component draws its puck with style layers (`mapbox-location-*-layer`, symbols or a `location-indicator` layer) added
when it is activated, so 3D layers added after it (objects, decks) painted over it. `RendererImpl` now draws every
layer whose ID starts `mapbox-location-`, and any `location-indicator` layer, after all other layers in the
translucent pass, at their own depth slice, just before this pass. Test: `render-tests/location-puck/over-3d` (an
extrusion after the puck's layers in the style; drawn by Native, since the web has no such layers).

**Differences from the web.**
- The web's shadow writes its alpha into the canvas (`blendFunc(SRC_ALPHA, ONE_MINUS_SRC_ALPHA)` applies to alpha
  too), so in a browser the page behind the map shows through the shadow (alpha 0.78 there), and it looks lighter
  over a light page. Native draws the web's premultiplied colour, opaque.
- Heights use Native's metres per pixel (6,378,137 m radius) where GL JS uses the mean radius: 0.1%.

**Tests.** Unit: `VehiclePuck.MeshesMatchTheWeb` and `.HoldsASteadySizeOnScreenBetweenLifeSizeAndTenTimes` (against
`test/fixtures/vehicle/web.json`, written by the web's own code: `bun ../../maplibre-native/scripts/parchment/vehicle-fixtures.ts`
from `../parchment/web`), `.PublishesEachNewPoseWithoutRestyling` (new update parameters per pose with the same
layers, none for an equal one), `.DrawsOverTheMapAndClears`; iOS `MLNMapViewVehiclePuckTests`; Android
`MapLibreMapTest.testSetVehiclePuckForwardsEachPose`. Render tests `render-tests/vehicle-puck/{hatchback, suv,
pickup-far, bike, plan, through-building, terrain}`, their `expected.png` the web's `VehicleLayer`
(`node scripts/parchment/render-web-reference.mjs --bundle scripts/parchment/reference/vehicle.ts <tests>`), allowed
0.2% for silhouette pixels. GL ES matches Metal in the ANGLE render tests (`terrain.32`), and the Android app draws it in guidance.

### Globe

Upstream's globe merged into the fork (B7). Behaviour, gestures, camera limits and the platform APIs are upstream's;
this section records what the merge changed and what the apps must do.

**Merge rules.**

- **Shaders.** Every vertex shader both sides changed keeps the fork's Mercator path under `#else` and takes upstream's
  under `PROJECTION_GLOBE` (GLSL in `shaders/`, MSL in `include/mln/shaders/mtl/`). Mercator therefore draws exactly as
  before: the drawable's own matrix, the terrain drape (`apply_drape_transform`), terrain elevation and the fork's
  attributes. Upstream's Mercator `projectTile(pos, rawPos)` also clips the globe's pole vertices; the fork's Mercator
  paths do the same with `clipGlobePole` (both preludes), so a subdivided bucket drawn in Mercator never shows its caps.
- **Projection data.** `LayerTweaker::getProjectionData` takes the fork's `renderToTerrain` flag, and an overload builds
  it from a matrix the tweaker made itself (line elevation, extrusions on terrain), so the `ProjectionUBO` and the
  drawable matrix always agree. Every backend now separates layers by depth range (#4868), so upstream's per-layer clip
  Z shift (`MLN_GLOBE_DEPTH_OFFSET_IN_SHADER`) is gone: `depth_offset` is always 0.
- **Elevated lines, circles, heatmap.** On the globe `line-elevation-profile` lines are drawn on the ground (the
  elevated variants set `v_lift = 0`, so the underground pass discards them and the overground pass draws them once);
  circles and heatmap kernels ignore the terrain there. The heatmap drawable UBO grows to 144 bytes for
  `globe_extrude_scale`.
- **Symbols.** Placement takes upstream's `TileProjector` / `LabelPlaneProjector`, which now carry the fork's
  `SymbolElevation` (terrain and `symbol-height-offset`), `SymbolShift` (`symbol-anchor-offset`, a shifted projector),
  isolated collision groups, the symbol clip and the label-plane fold check. Mercator keeps the fork's behaviour:
  `*-translate` stays in the drawable matrix (`translationPoint` is zero off the globe), collision boxes stay upright
  rectangles about the anchor (upstream's 8-point `projectCollisionBox` runs only on the globe), and variable anchors
  shift as before. The symbol shaders take the fork's matrices on Mercator (`getLabelPlaneMatrix(posMatrix, …)`) and
  upstream's on the globe; `SymbolDrawableUBO` grows to 352 bytes for the globe fields (`is_along_line`,
  `is_variable_anchor`, `pitched_scale`, `translation`). Screen-space symbols draw with the Mercator variant on both.
  `captureRenderedFeatures` dispatches to upstream's globe version (`captureRenderedFeaturesGlobe`).
- **Terrain and shading stand aside on the globe.** While the transform draws a globe (`isGlobeRendering`, projection
  transition above 0) the orchestrator drops the `RenderTerrain` and hands `RenderShading` no options, so the terrain
  mesh, drape, relief shading, sun shadows, occlusion and lamplight are off; they come back once the projection has
  blended to Mercator (zoom 12 with the `globe` projection). The terrain's DEM tiles stay in their source, so
  the mesh rebuilds without refetching. The extrusion shaders also skip the shading branch under `PROJECTION_GLOBE`.
  GL JS draws terrain on the globe; the fork does not (see the B7 report).
- **Not taken.** The fill-extrusion bucket keeps the fork's build (rounded corners, the terrain anchor), without
  upstream's globe subdivision of walls and roofs: a building wider than a few degrees cuts through the sphere.
  Parchment draws extrusions only above the transition zoom. `Subdivision.FillExtrusion*` are disabled for it. The
  Vulkan and WebGPU shader headers keep the fork's side (not maintained, see Distribution). Fill polygons with
  `fill-rounded-corner-distance` are not subdivided (the rounded-corner buffers are per ring vertex).
- **Render tests.** Upstream's `render-tests/projection/globe/*` run on Metal (72 of 76 pass; `fill-extrusion` and
  `fill-extrusion-translate` are ignored for the bucket above). Upstream's new Mercator symbol tests
  (`text-translate/*`, `text-variable-anchor/text-translate`, `text-variable-anchor/translate-variants/*`) are ignored,
  and the four existing tests whose expectations upstream redrew for those fixes
  (`text-variable-anchor{,-offset}/{pitched,rotated}-with-map`, `text-pitch-alignment/map-text-rotation-alignment-viewport`,
  `debug/collision-icon-text-line-translate`) keep the fork's earlier `expected.png`, since Mercator symbols behave as
  before. `projection/globe/antimeridian-overdraw/line-gradient-dasharray` stays ignored as upstream ships it. On the
  Android emulator's OpenGL ES (`render-test/android`, `assembleOpenglDebug`) the 11 globe tests upstream runs there
  pass (it ignores the other 61 for want of GL expectations), with the decks, tunnels, shading and terrain-relief tests.
- **Render-test runner memory.** Each frame autoreleases Metal objects and a test process has no run loop to drain
  them, so a single run of the whole suite grew to about 3 GB before the globe (on `parchment/main` alone) and ran
  out of GPU memory with it. `render-test/render_test.cpp` now drains an `NS::AutoreleasePool` per test on Metal; the
  default build runs the full suite (1,574 passed) under 0.5 GB. The core's `MLN_CREATE_AUTORELEASEPOOL` stays off.

**What the apps must call.**

- Turn the globe on by writing the root `"projection": {"type": "globe"}` into the style JSON they load, as the web's
  `MapLibreStrategy` does (`builtStyle`). Upstream exposes no runtime setter on iOS or Android; switching to Mercator is a
  style reload with `{"type": "mercator"}` (or no key). `globe` is upstream's preset: the globe until zoom 11, blending
  to Mercator by 12, as GL JS's.
- Whether the globe is drawing: core `Map::isGlobeRendering()` (no platform wrapper; the apps can mirror the web's
  `globeRendersAt`, zoom below 12). For views placed over the map: iOS `-[MLNMapView isCoordinateOccluded:]`, Android
  `Projection.isLocationOccluded(LatLng)`.
- Leave terrain and shading set: the engine suspends them on the globe. Clear `nearFarZ` while the globe draws (plan
  view is Mercator only).

### Sky

The style's `sky` in Mercator (`terrain.47`), GL JS's `drawSky`. Upstream Native drew no sky, so with no background layer
whatever the map left empty showed the clear colour: in Aerial, which has no layers of its own, the space above the
terrain and the far terrain whose imagery had not come in were transparent, black on Android. The emulator was not to
blame: Metal and ANGLE drew the same holes.

- **Style:** `style::Sky` (`include/mln/style/sky.hpp`, `Converter<Sky>`): `sky-color` (`#88C6FC`), `horizon-color`
  (white), `fog-color` (white) and `sky-horizon-blend` (0.8), each a constant or a zoom expression, evaluated at the
  frame's zoom (`Sky::evaluate`). `Parser::parseSky`, `Style::Impl::getSky`, `UpdateParameters::sky`. The fog's
  ground and horizon blends and `atmosphere-blend` are read by GL JS's spec but not drawn here; the apps haze the
  terrain into `fog-color` with `Map::setTerrainHaze`.
- **Pass** (`SkyPass`, `src/mln/renderer/sky_pass.{hpp,cpp}`): one triangle over the view, drawn first in the opaque
  pass, with no depth, stencil or blending, so every layer covers it. Off on the globe (the globe sky draws there).
- **Horizon** (GL JS's `getMercatorSkyHorizon`): how far above the view's centre the sky starts is the larger of
  `cameraToCenter × min(tan(90° − pitch) × 0.85, tan(89.25° − pitch))` and where the ground meets the far plane,
  `cameraToCenter × (cos pitch − cameraHeight / farZ) / sin pitch − 1`, with `cameraHeight = cameraToCenter × cos pitch`
  plus the centre's altitude above sea level in pixels and `farZ` the drawn projection's (`TransformState::getFarZ`,
  split out of `getProjMatrix`). The centre is the padded one; roll turns the line.
- **Shader** (`SkyShader`: `shaders/sky.{vertex,fragment}.glsl`, `include/mln/shaders/mtl/sky.hpp`; `SkyDrawableUBO`,
  80 B: sky, horizon and fog colours premultiplied, a point on the horizon and the direction up the sky in framebuffer
  pixels with y down, the blend in pixels, the framebuffer height). `blend` is the distance above the line; at or
  below 0 the fog colour, under `sky-horizon-blend × height / 2` pixels `mix(sky, horizon, (1 − blend / that)²)`,
  above it the sky colour. GL ES flips `gl_FragCoord.y` with the framebuffer height.
- **Terrain over the fog:** the terrain is drawn unblended, so an empty drape (far tiles without imagery) wrote
  transparent pixels over the sky. `TerrainEvaluatedPropsUBO` grows to 96 B with `backdrop`, the sky's fog colour or
  clear without a sky (`RenderTerrain::getBackdrop`), and the terrain fragment ends with `color += backdrop × (1 −
  color.a)`: the drape laid over the fog, as blending would, without turning on blending, which tiled GPUs would pay for.

**Differences from GL JS.** Below the horizon GL JS leaves what the map does not draw transparent (the page shows);
Native fills it with `fog-color`. Native's far plane reaches nearly to the true horizon (its tangent clamp is 0.99), so
at a steep pitch the sky starts higher than the web's: 101 px above the centre of a 256 px view at pitch 75, where
GL JS's nearer far plane cuts the ground at 87.5 px. Either way it starts where the drawn ground ends.

**Tests.** Render, Metal and ANGLE: `sky/horizon`, `sky/horizon-roll` (rolled, with a zoom-dependent blend; both
with a clear fog, checked against the web fork's own render of the same style: the same colours, blend and roll, the
horizon as above), `sky/ground` (no gap between the ground's far edge and the sky), `sky/terrain-empty-drape`
(terrain with imagery that stops short of the horizon and no background: no transparent pixel). Unit:
`SkyPass.*`, `StyleParser.Sky`.

### Globe sky

A port of the web app's `GlobeSky` (`web/src/lib/map-globe/globe-sky.ts` and its modules), which the web adds as a
custom layer above every style layer. Here it is an engine pass.

**API.**

| | Core (`mln::Map`) | iOS | Android |
|---|---|---|---|
| Options | `setGlobeSky(std::optional<GlobeSkyOptions>)`, `getGlobeSky()` | `MLNMapView.globeSky` (`MLNGlobeSkyOptions`, `nil` = none) | `MapLibreMap.setGlobeSky(@Nullable GlobeSkyOptions)`, `getGlobeSky()` |
| Images | `setGlobeSkyImage(GlobeSkyImage, PremultipliedImage)` | `-[MLNMapView setGlobeSkyImage:forKind:]` (`MLNGlobeSkyImage`) | `MapLibreMap.setGlobeSkyImage(@GlobeSkyOptions.Image int, Bitmap)` |

`GlobeSkyOptions` (`include/mln/map/globe_sky.hpp`): `satellite` (satellite or hybrid basemap: darker nights, the moon,
ocean glint, clouds), `hidden` (leave space to whatever is behind the map: the web's engraved standard theme), `lighting`
(the app's Day & Night layer is on; the web reads that layer's visibility), `clouds` (clouds on another basemap; the web
embed's `clouds=1`), `time` (unset = now, read each redraw). iOS: `satellite`, `hidden`, `lighting`, `clouds`, `date`;
Android: `new GlobeSkyOptions(satellite, hidden, lighting, clouds, @Nullable Long timeMillis)`.

The six images are the web's `assets/map-globe` files, handed in once: night lights, Milky Way, transmittance
(`transmittance.png`), clouds, ocean mask, moon (`GlobeSkyImage` order; Android `IMAGE_NIGHT_LIGHTS` … `IMAGE_MOON`). The
single-channel ones are read from red. A missing image binds a 1×1 black placeholder with blend 0, as the web does; a
given one fades in over 600 ms (at once on a still render). The map keeps them in memory as RGBA (about 100 MB at full
size), so the apps should downscale the 4096-wide ones or accept it.

**Behaviour.** Exactly the web's: drawn only while the projection transition is at least 0.999, below zoom 6 and not
`hidden`, with opacity `smoothstep` of `1 − clamp((zoom − 4) / 2)`; one full-screen triangle, `u_inverse` the inverse of
the globe's unit-sphere view-projection (`TransformState::getInverseGlobeViewProjectionMatrix`, GL JS's
`defaultProjectionData.mainMatrix`), blend ONE / ONE_MINUS_SRC_ALPHA, no depth, stencil or culling. The fragment shader
is the web's expanded shader (atmosphere, clouds, ocean, moon chunks) with its scalar uniforms in
`GlobeSkyDrawableUBO` (224 bytes). The CPU side (`src/mln/globe/globe_sky_math.{hpp,cpp}`) ports `globeSunDirection`,
`moonPosition`, `galacticRotation`, `meterExposure` and the `Exposure` easing; still renders take the exposure's
target at once.

**Shaders and buffers.** `shaders/globe_sky.{vertex,fragment}.glsl`, `include/mln/shaders/mtl/globe_sky.hpp`; texture
units 0–5 night lights, Milky Way, transmittance, clouds, ocean, moon (`idGlobeSky*Texture`, which raises
`maxTextureCountPerShader` to 6). Images are uploaded with mip chains (repeat in U, clamp in V; transmittance clamps,
no mips).

**Draw order.** `RenderOrchestrator::updateLayers` updates `GlobeSkyPass` after the globe depth pass and invalidates
while the exposure or a fade moves; `RendererImpl` draws its layer group at the end of the translucent pass, after every
layer, like the web's custom layer added without a `beforeId`. The drawable is rebuilt whenever the group is empty, so
the Android emulator's per-frame drawable clear does not lose it.

**Differences from the web.** The images come from the app (the web fetches them, and a live cloud feed every 3 hours);
`lighting` is a flag (the core does not know the Day & Night layer); with `time` unset the sun moves only when the map
redraws (the web also repaints each minute on satellite). Metal's `fract` in the star hash can move single stars a
pixel.

**Render tests.** `render-tests/globe-sky/world-day` (unlit) and `world-lighting` (`lighting`, 2026-06-21 12:00 UTC),
on Metal and the Android emulator's OpenGL ES, set with the render-test operation `setGlobeSky` (options plus `images`, fixture paths under `image/globe-sky/`, also in
`cache-style.db`). Their `expected.png` are the web app's `GlobeSky` drawn by the web fork through
`scripts/parchment/render-web-reference.mjs --bundle scripts/parchment/reference/globe-sky.ts`. `world-day` allows
0.002: on the limb the halo adds light, so a pixel's premultiplied colour exceeds its alpha, and the native harness's
`util::unpremultiply` wraps it past 255 where the web's clamps.

**Day & night on the globe.** With the sky lighting the dark side, the apps switch the Day & Night overlay to
`dayNightOpacity(true)` (the web's `globe` argument), which leaves the globe's low zooms to the sky.

### Photorealistic 3D

Step 16b of the app's `docs/native/features/16b-photorealistic-3d.md`. The web draws Google's Photorealistic 3D Tiles
with `3d-tiles-renderer` and three.js in a custom layer (`web/src/lib/imagery/photorealistic-layer.ts`); native draws
them with a style source and layer in the core, one implementation for Metal and OpenGL ES.

**Not Cesium Native.** The plan was to build on Cesium Native. Its dependency tree (s2geometry with abseil, KTX-Software,
spdlog, async++, ada, uriparser, tinyxml2) would need Bazel rules for the iOS build. Google's tiles need little of
it: explicit tilesets with REPLACE refinement, boxes, Draco-compressed glTF and JPEG textures. So the fork has its own
small loader (`src/mln/tiles3d/`, about 900 lines). Only Draco's decoder is vendored (`vendor/draco`, 1.5.7, 61
decoder sources; `vendor/draco.cmake`, `//vendor:draco`, features in `vendor/draco-config/draco/draco_features.h`).
The parts of 3D Tiles that Google doesn't use are left out: implicit tiling, `b3dm`/`i3dm`/`pnts`, KTX2/Basis,
`EXT_meshopt_compression`, metadata, and `ADD` refinement beyond drawing the tile with its children.

**Style spec.**
- Source `{"type": "3d-tiles", "url": <root tileset>}` (`style::Tiles3DSource`, `SourceType::Tiles3D`). The source
  carries only the URL; its `RenderTiles3DSource` has no pyramid. Offline packs skip it, since Google's terms forbid
  storing tiles beyond their headers. Both SDKs wrap it as their generic unknown source.
- Layer `{"type": "mesh-3d", "source": <id>, "minzoom": 12}` (`style::Mesh3DLayer`, core-only on darwin and Android,
  registered in the three layer managers), placed by `before`. It has no paint or layout properties.
  `Tiles3DSource::supportsLayerType` takes only `mesh-3d`.
- The apps put the layer directly above the imagery rasters, with `minzoom` 12 (the web's `PHOTOREALISTIC_MIN_ZOOM`).
  Below its minzoom the layer isn't rendered and its credits empty.

**Credits.** `Map::getMeshCredits()`, `MapObserver::onMeshCreditsChanged(credits)` and
`RendererObserver::onMeshCreditsChanged`, which the Android frontend forwards. The list holds each drawn tile's glTF
`asset.copyright`, split at `;` and trimmed, ordered by how many drawn tiles carry it, most first (ties keep
code-unit order). `RenderOrchestrator::updateLayers` merges the lists of the `mesh-3d` layers drawn.

| | iOS | Android |
|---|---|---|
| Read | `MLNMapView.meshCredits` | `MapLibreMap.getMeshCredits()` (JNI `nativeGetMeshCredits`) |
| Told | `-mapView:didChangeMeshCredits:` (`MLNMapViewDelegate`) | `MapView.addOnMeshCreditsChangedListener` (JNI calls `NativeMapView.onMeshCreditsChanged`, kept in `proguard-rules.pro`) |
| SDK attribution | listed first in the attribution sheet | listed first in `AttributionDialogManager` |

Google's terms also want its logo beside the mesh. The SDKs don't draw it; the app does.

**Loading** (`RenderMesh3DLayer`, render thread).
- The root URL is a tile of its own with tileset content, so the root and every external tileset load the same way.
- URIs resolve against their tileset's URL (`tiles3d::UrlRules`). A path under `/v1/3dtiles/`, whether on Google's
  host or bare, is rewritten to the directory of the root URL. That is the web's `ProxyPathsPlugin`: the app's
  proxy serves `<api>/proxy/google/3dtiles/root.json`.
- The first `session` query parameter seen is added to every later URL that lacks one, as Google requires (the web's
  `GoogleCloudAuthPlugin`). A `key` on the root URL is carried the same way, for direct use without a proxy.
- **Renewing the session** (`terrain.51`, the web's `photorealistic-session.ts`). Google's session expires after 3 to
  4 hours, and a tile asked for with it gets a 400; before, the tile failed, and new areas stopped loading until the
  style loaded again. Each request is signed when it is sent (`UrlRules::sign`), and its failure judged by
  `tiles3d::verdictFor` (`src/mln/tiles3d/session.{hpp,cpp}`), as the web's `photorealisticVerdict`:
  - a 401, 403, 429 or 501 refuses: the source stops, as before;
  - a 400 on a request that carried a session, with none being fetched and none fetched in the last 10 minutes
    (`renewInterval`), renews: the tile goes back to unloaded, no tile is asked for until the root has answered, and
    the root is asked again without a session (`Resource::LoadingMethod::NetworkOnly`, `StoragePolicy::Volatile`).
    The session in its links (`tiles3d::sessionOf`, the first found walking down from the root) replaces the old one
    on every later request (`UrlRules::renew`): `sign` puts it in place of whatever session a URL read before carries;
  - the same 400 while a renewal runs, or on a request sent with a session since replaced, retries: the tile goes back
    to unloaded and is asked for again, with the fresh session, when next wanted;
  - any other answer, and a 400 within 10 minutes of a renewal with the current session, is kept: the tile fails as
    before. So each tile is asked again once per renewal, and the root, which Google bills, at most once every 10
    minutes. A refusal from the root stops the source; a root without a session in its links leaves the old one.
- **Reused paths.** The links read before a renewal name Google's paths from the old root. Whether Google serves them
  with the new session was not checked against its servers (the proxy needs a signed-in premium session); the web
  assumes it does and only re-signs them. Native handles both: the renewal keeps the root it fetched, and if the
  first answer to a request signed with the new session is a 400, the old paths do not take it, so the tile tree is
  read again from that root (`rebuildFromRenewedRoot`: drawables, uploads and open requests dropped, as on a new URL),
  without asking for the root again. The first success with the new session drops the kept root.
- Requests go through the map's `FileSource` as `Resource::Kind::Unknown` with `StoragePolicy::Volatile`. So the app's
  bearer token and headers apply: iOS `MLNNetworkConfiguration`, Android's OkHttp client. Nothing reaches the ambient
  database cache; only the platform's HTTP cache keeps tiles, honouring `Cache-Control`, `Expires` and `ETag`.
- At most 12 requests are open at once. Wanted tiles are asked for shallowest first, then nearest.
- **Stops.** A 401, 403, 429 or 501, read from the platforms' `"HTTP status code N"` message and `Reason::RateLimit`,
  stops the source until the style loads again. Open requests are cancelled and the tiles already drawn stay.
- Server and connection errors stay open, so the file source retries them with its own backoff. Any other error fails
  the tile.
- Tileset JSON is parsed on the render thread. glTF is parsed on the background scheduler (`tiles3d::parseGlbContent`).
  Parsed tiles go onto the GPU in the next frames: 2 a frame while the camera changes, 6 when it rests.

**glTF content** (`content.cpp`):
- **What it reads:** GLB 2.0 with its own binary chunk; node `matrix` or TRS; `CESIUM_RTC`; and of triangle
  primitives, `POSITION`, `TEXCOORD_0` (both plain accessors, or `KHR_draco_mesh_compression` through Draco's
  decoder), `indices`, and the material's `baseColorFactor` and `baseColorTexture`, decoded with the platform's
  `decodeImage` on the worker.
- **Placing:** each vertex goes `tile transform × RTC × y-up→z-up × node` to ECEF in double. Then WGS84 geodetic,
  then spherical Mercator, then metres east and south of the anchor (the tile's box centre) at that latitude's Mercator
  scale, with up as the ellipsoid height. The result is stored as float `{x, y, z, u, v}`.
- **Why per vertex:** each vertex reaches Mercator through its own latitude and longitude, as the imagery does, so the
  mesh lands on the rasters exactly. It also carries the spherical-Mercator stretch of WGS84 latitude, about 0.3%
  north–south.
- **Parts:** primitives over 65,535 vertices are cut into parts that 16-bit indices reach.
- **Ground grid:** each tile keeps a 32 × 32 grid over its Mercator bounds of the highest surface at each cell centre,
  rasterised from its triangles. That is what a ray straight down meets there. The vertices and images are freed once
  on the GPU; the grid, credits and anchor stay.

**Selection** (`selection.cpp`, the web's `TilesRenderer.update` with `errorTarget`):
- **Screen-space error:** `sse = geometricError × viewportHeight / (2 tan(fovy / 2) × distance)`. Here
  `viewportHeight` is the logical height, as the web's `setResolution` uses CSS pixels. `distance` is from the eye, in
  ECEF from `TransformState::getFreeCameraOptions().position`, to the tile's oriented box.
- **Error target:** 16 px at `RenderQuality::High`, 24 at `Balanced`, 32 at `Battery`.
- **Culling:** a box with a half axis under 100 km is culled when all 8 corners fall outside the same side plane of
  the layer's clip matrix, or all lie behind the eye. Each corner goes through geodetic and Mercator, with height plus
  the ground offset. Larger boxes are never culled.
- **Before the ground is measured** (`terrain.47`): no drawn tile has given the ground offset yet, so each box is culled
  as if its lowest corner stood on the map's ground at the centre (`View::groundMeasured`, `groundHeight`: the terrain
  there, or sea level), where it will be drawn. With the measured offset of 0 instead, a pitched camera lower than
  the tiles' ellipsoid height (Charlotte's 198 m: z16.5, pitch 45 or 60, 256 px, no terrain) culled every tile, drew
  none, and so never measured the ground. Until a measurement succeeds, `measureGround` tries every frame rather than
  every 30. Tests: `Tiles3D.CullsUnmeasuredTilesOnTheMapGround`, `Mesh3DLayer.DrawsUnderAPitchedCameraBelowItsHeight`.
- **Refining (REPLACE):** a tile refines when its error is over the target and it has children. It draws in place of
  its children until every visible child can draw: loaded, failed, culled, or empty. Children are asked for
  meanwhile, and the parent too when it isn't loaded. Partial children are drawn only when the parent can't be.
- **ADD tiles** draw with their children. Tileset tiles always descend into their loaded children.

**Memory.**
- **Budget:** loaded tiles count their vertex, index and texture bytes, with mips as 4/3. The budget is 256 MB at
  `High` and 128 MB below.
- **Eviction:** past the budget, tiles not drawn this frame are freed oldest first. Any tile not drawn for 600 frames
  goes regardless, which stands in for `UnloadTilesPlugin`.
- **Tilesets:** an external tileset whose tiles were all unused for 3,600 frames is dropped and reloaded on demand.

**Placing and depth** (the web's `enuToMercator`, `measureGround` and its two depth clears):
- **Per-tile matrix:** each tile draws with `anchorMatrix(camera, x, y, groundOffset × perMetre, perMetre)`, the
  landmarks' composition in double. `camera` is the extrusions' projection, scaled by world size and metres per unit:
  `projMatrix` under terrain, else `nearClippedProjMatrix`, remapped to [0, 1] off GL under terrain. This is the web's
  ENU frame per tile instead of one frame re-anchored every 2 km, so nothing re-anchors.
- **Ground:** every 30 frames, sample nine points at −150, 0 and 150 m east and north of the map's centre. Each takes
  the finest drawn tile with geometric error ≤ 40 m whose grid covers it. The lowest of the nine meets the map's
  ground there: the terrain's height at the centre with terrain on, otherwise 0.
- **Ground with terrain:** shifts over 150 m are ignored, as the web does.
- **Ground without terrain:** any shift is taken. The streets go to sea level, where the web would leave
  ellipsoid-height towers floating wherever the ground is over 150 m up. The error limit stands in for the web's
  150 m guard against coarse tiles.
- **Depth clears:** two full-screen quads (draw priorities `INT64_MIN` and `INT64_MAX`) write depth 1 with depth
  `Always` and colour off. They are the web's `clearDepth()` before and after the mesh, so its streets don't sink under
  terrain and later layers (labels, lines) draw over towers. Mesh drawables test `LessEqual` and write over
  `[0, 1]`.
- **Faces:** back faces are culled with anticlockwise fronts. The east–south–up frame mirrors the tile's, as the
  landmarks' does.
- **Globe:** the layer draws nothing while the globe renders.

**Shader** `Mesh3DShader` (`shaders/mesh_3d.{vertex,fragment}.glsl`, MSL in `include/mln/shaders/mtl/mesh_3d.hpp`):
- **Vertex shader:** `a_position` (float3) and `a_uv` (float2), interleaved in one 20-byte buffer
  (`tiles3d::MeshVertex`). `gl_Position = mesh_matrix × position`, or with `mesh_params.x` set (the clearing quad)
  the position as clip x and y.
- **Fragment shader:** unlit: `texture(u_image, uv).rgb × mesh_color.rgb`, alpha 1. Photogrammetry carries its own
  light. The web's three.js decodes sRGB and writes sRGB, so it is the identity there too.
- **Uniforms:** one block, `Mesh3DDrawableUBO`, 96 B: `matrix`, `color` (base colour factor) and `params`. One
  texture, `u_image` (`idMesh3DImageTexture`), sampled linear with mipmaps and clamped. A primitive without one gets a
  1 × 1 white texture.
- **Not done yet:** no terrain haze, horizon fade or shading receive.

**Wakes.** Replies ask for a frame through the orchestrator's `layerWake()` (see [3D objects](#3d-objects)). A frame
that leaves parsed tiles waiting asks for the next.

**Porting** (web fork, or other engines):
- Keep the same URL rules, error target, budgets and stop codes. The ground rule must differ without terrain, as above.
- The selection and content code is platform-free C++ (`src/mln/tiles3d/`).
- The engine needs only a per-drawable matrix, one texture, and a way to clear depth inside the layer.

**Tests.**
- **Unit** `Tiles3D.*` (`test/tiles3d/tiles3d.test.cpp`): geodesy round trip, proxy and session URLs, tileset parsing
  with an external tileset, Draco content in the map's frame with its ground grid and credits, the parent standing in
  until every visible child loads, and culling.
- **Fixture:** `metrics/integration/tiles/3dtiles/charlotte/` (`python3 scripts/parchment/make-tiles3d-fixture.py`,
  which runs `@gltf-transform/cli draco` through npx). It is a 400 m block over uptown Charlotte at 198 m above the
  ellipsoid: a plain-glTF root and four Draco quadrants, one through an external tileset.
- **Session** `Tiles3DSession.*` (the web's `photorealistic-session.test.ts`: renew, refuse, keep, retry, the interval;
  statuses read from responses; the session in a root's links; a renewed session replacing the one a stored link
  carries). `Mesh3DLayer.AnExpiredSessionIsRenewedFromTheRoot`, `.PathsThatRefuseTheFreshSessionAreReadAgainFromTheRenewedRoot`,
  `.ASessionIsRenewedAtMostOnceAnInterval` and `.ARefusalStopsWithoutRenewing` serve the fixture as Google would, each
  root answer naming a new session, and check the root requests, the sessions tiles were asked with and the image.
- **Emulator:** `Mesh3DLayer.DrawsWhenEveryFrameRemovesTheDrawables` (`test/renderer/idle_frames.test.cpp`) draws
  the fixture in a continuous map with and without the Goldfish mitigation: the same image, each tile asked for once
  (before the fix: nothing drawn, every tile fetched 335 times).
- **Render tests:** not written yet.

**Android emulator** (`terrain.46`). Upstream's Goldfish mitigation (`RenderOrchestrator::androidGoldfishMitigationEnabled`,
set by Android's `MapRenderer` when it runs in the emulator with OpenGL) calls `removeAllDrawables` on every layer before
each frame, to keep the emulator's GL translation from crashing. This layer used to reset its uploaded tiles there,
whose vertices it had freed after upload, so it fetched them again every frame and drew nothing. Now each uploaded tile
keeps what is on the GPU: its textures and, per primitive part, the shared vertex and index vectors with their counts,
image index and base colour (`TileDraw::parts`). `removeAllDrawables` forgets only the drawables (and the two depth
clears); the next `update` builds them again from the parts (`buildDrawables`), which on the emulator is every frame,
as for every other layer. No tile is unloaded, no request made, and the GPU buffers stay (the vectors already held them
for the drawables, so memory is unchanged on devices). A new `3d-tiles` URL (`reset`) still drops everything.

**Known issues.**
- **Draped rasters and `maxzoom` under terrain:** found while wiring the apps. A draped raster layer with `maxzoom` 12
  draws nothing in a pitched view under terrain at z11.5. It draws at pitch 0, with terrain off, at z10.5, or without
  the `maxzoom`. The apps leave the imagery uncapped under the mesh for now.

## GLSL uniform block check

OpenGL ES refuses shaders that Metal and desktop GL accept, so these mistakes only show on Android:

- a uniform block shared by a `.vertex.glsl` and `.fragment.glsl` pair with different members: the program does not link, and draws nothing;
- a block member named like a member of another block, or like a plain uniform or sampler, in one stage: GLSL ES puts block members in the stage's global scope, so the shader does not compile ("redefinition of an interface block member name"). The shading receivers include `ShadingUBO` (`u_sun`, `u_light`, `u_shade`, ...) and the samplers `u_sun_shadow`, `u_occlusion` and `u_lights`, so a receiver's own blocks must not reuse those names. `terrain.19` shipped `ObjectPropsUBO.u_light` and `ObjectDrawableUBO.u_occlusion`, and no object drew on Android; they are `u_lighting` and `u_crown` since `terrain.20` (`lighting` and `crown` in the C++ and Metal structs).
- the same across the program's two stages, for blocks without instance names: the link fails ("Ambiguous field 'u_light' in blocks 'ShadingUBO' (VERTEX shader) and 'DeckPropsUBO' (FRAGMENT shader) which don't have instance names"). `terrain.28` shipped `DeckPropsUBO.u_light` in the deck's vertex shader while its fragment shader included `_shading.glsl`, and no deck drew on Android; it is `u_deck_light` since `terrain.29` (`deck_light` in the C++ and Metal structs).

`scripts/parchment/check-glsl-ubo.mjs` checks all three, linking each pair after its prelude (`--self-test` runs its own cases). `build-android.sh` runs it first; run it yourself after editing a shader. `scripts/parchment/validate-glsl-es.mjs` compiles every generated GL shader as OpenGL ES 3.00 with `glslangValidator` (`brew install glslang`): with none of its `HAS_UNIFORM_*` defines, with all of them, and with each alone. It also fails a shader declaring a function named like a desktop GLSL built-in (`noise3`, `texture2D`, ...): GLSL ES leaves those names free, but the Android emulator translates GLSL ES to desktop GLSL, where such a declaration clashes with the built-in and the program does not compile. The landmarks' `noise3` did exactly that from `terrain.21` until `terrain.32` (it is `landmark_noise3` now, as in the Metal shader), so on the emulator the whole map drew nothing once a landmark was in view.
