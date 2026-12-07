#!/usr/bin/env bash
# Builds MapLibre.xcframework (Metal) into dist-parchment/ios.
#   build-ios.sh            arm64 device + arm64 simulator, optimized, no LTO (fast iteration)
#   build-ios.sh --release  all upstream slices, thin LTO, stripped, dSYMs (what a release ships)
# Env: BAZEL_FLAGS adds flags to the build, e.g. "--jobs=6 --local_ram_resources=6144" on a busy machine.
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
out="$root/dist-parchment/ios"
target=MapLibre.dynamic.arm64
flags=()

case "${1:-}" in
  --release)
    target=MapLibre.dynamic
    flags=(--features=dead_strip,thin_lto --objc_enable_binary_stripping --apple_generate_dsym)
    ;;
  "") ;;
  *) echo "usage: $0 [--release]" >&2; exit 1 ;;
esac

command -v bazel >/dev/null || { echo "bazel missing: brew install bazelisk" >&2; exit 1; }

cd "$root"
git submodule update --init --recursive --jobs 8 >/dev/null

version="$(cat platform/ios/VERSION)"
start=$SECONDS
bazel build --compilation_mode=opt --//:renderer=metal \
  --disk_cache="$HOME/.cache/maplibre-native-bazel" \
  ${flags[@]+"${flags[@]}"} ${BAZEL_FLAGS:-} "//platform/ios:$target" --embed_label="maplibre_ios_$version"

zip="$(bazel info --compilation_mode=opt bazel-bin)/platform/ios/$target.xcframework.zip"
rm -rf "$out" && mkdir -p "$out"
cp "$zip" "$out/MapLibre.xcframework.zip" && chmod +w "$out/MapLibre.xcframework.zip"
unzip -q "$out/MapLibre.xcframework.zip" -d "$out"
swift package compute-checksum "$out/MapLibre.xcframework.zip" > "$out/MapLibre.xcframework.zip.checksum"

echo "Built $target in $((SECONDS - start))s"
echo "  $out/MapLibre.xcframework ($(du -sh "$out/MapLibre.xcframework" | cut -f1))"
echo "  $out/MapLibre.xcframework.zip ($(du -h "$out/MapLibre.xcframework.zip" | cut -f1), checksum $(cat "$out/MapLibre.xcframework.zip.checksum"))"
