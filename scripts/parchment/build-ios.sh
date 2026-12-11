#!/usr/bin/env bash
# Builds MapLibre.xcframework (Metal) into dist-parchment/ios.
#   build-ios.sh                 arm64 device + arm64 simulator, optimized, no LTO (fast iteration)
#   build-ios.sh --release       all upstream slices, thin LTO, stripped, dSYMs (what a release ships)
#   build-ios.sh --maccatalyst   also builds the arm64 Mac Catalyst slice; combines with --release
# Env: BAZEL_FLAGS adds flags to the build, e.g. "--jobs=6 --local_ram_resources=6144" on a busy machine.
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
out="$root/dist-parchment/ios"
target=MapLibre.dynamic.arm64
flags=()
catalyst=false

for arg in "$@"; do
  case "$arg" in
    --release)
      target=MapLibre.dynamic
      flags=(--features=dead_strip,thin_lto --objc_enable_binary_stripping --apple_generate_dsym)
      ;;
    --maccatalyst) catalyst=true ;;
    *) echo "usage: $0 [--release] [--maccatalyst]" >&2; exit 1 ;;
  esac
done

command -v bazel >/dev/null || { echo "bazel missing: brew install bazelisk" >&2; exit 1; }

cd "$root"
git submodule update --init --recursive --jobs 8 >/dev/null

version="$(cat platform/ios/VERSION)"
common=(--compilation_mode=opt --//:renderer=metal --disk_cache="$HOME/.cache/maplibre-native-bazel"
  ${flags[@]+"${flags[@]}"} ${BAZEL_FLAGS:-} --embed_label="maplibre_ios_$version")
start=$SECONDS
bazel build "${common[@]}" "//platform/ios:$target"
bin="$(bazel info --compilation_mode=opt bazel-bin)/platform/ios"

stage="$(mktemp -d)"
trap 'rm -rf "$stage"' EXIT
unzip -q "$bin/$target.xcframework.zip" -d "$stage/ios"

if $catalyst; then
  # rules_apple has no Catalyst platform: build the macOS slice and retarget it. The toolchain's own -target comes
  # after --linkopt, so default_required_flags (which adds it) is switched off and the target passed to both steps.
  min=15.5
  sdk='__BAZEL_XCODE_SDKROOT__'
  ios_support="$sdk/System/iOSSupport"
  bazel build "${common[@]}" --//platform/macos:macos_loop=maccatalyst --features=-default_required_flags \
    --copt=--target=arm64-apple-ios$min-macabi \
    --copt=-iframework$ios_support/System/Library/Frameworks --copt=-isystem$ios_support/usr/include \
    --linkopt=--target=arm64-apple-ios$min-macabi \
    --linkopt=-iframework$ios_support/System/Library/Frameworks --linkopt=-L$ios_support/usr/lib \
    //platform/ios:MapLibre.dynamic.maccatalyst
  unzip -q "$bin/MapLibre.dynamic.maccatalyst.xcframework.zip" -d "$stage/catalyst"
  "$root/scripts/parchment/catalyst-framework.sh" "$stage/catalyst/MapLibre.xcframework/macos-arm64/MapLibre.framework" \
    "$root/platform/ios/resources/Images.xcassets" "$min"

  args=()
  for slice in "$stage"/ios/MapLibre.xcframework/*/ "$stage"/catalyst/MapLibre.xcframework/*/; do
    args+=(-framework "${slice}MapLibre.framework")
    for dsym in "$slice"dSYMs/*.dSYM; do [ -e "$dsym" ] && args+=(-debug-symbols "$dsym"); done
  done
  xcodebuild -create-xcframework "${args[@]}" -output "$stage/MapLibre.xcframework" >/dev/null
  (cd "$stage" && zip -qry MapLibre.xcframework.zip MapLibre.xcframework)
  zip="$stage/MapLibre.xcframework.zip"
else
  zip="$bin/$target.xcframework.zip"
fi

# Swap the new build in whole, so an app build linking the old one never sees a half-written framework.
mkdir -p "$root/dist-parchment"
next="$(mktemp -d "$root/dist-parchment/ios.XXXX")"
cp "$zip" "$next/MapLibre.xcframework.zip" && chmod +w "$next/MapLibre.xcframework.zip"
unzip -q "$next/MapLibre.xcframework.zip" -d "$next"
swift package compute-checksum "$next/MapLibre.xcframework.zip" > "$next/MapLibre.xcframework.zip.checksum"
rm -rf "$out" && mv "$next" "$out"

echo "Built $target$($catalyst && echo ' + maccatalyst') in $((SECONDS - start))s"
echo "  $out/MapLibre.xcframework ($(du -sh "$out/MapLibre.xcframework" | cut -f1): $(ls "$out/MapLibre.xcframework" | grep -v Info.plist | tr '\n' ' '))"
echo "  $out/MapLibre.xcframework.zip ($(du -h "$out/MapLibre.xcframework.zip" | cut -f1), checksum $(cat "$out/MapLibre.xcframework.zip.checksum"))"
