#!/usr/bin/env bash
# Builds the MapLibre Android AAR and publishes it to a local Maven repo in dist-parchment/android.
#   build-android.sh                    OpenGL ES, Release, arm64-v8a only, no LTO (fast iteration)
#   build-android.sh --release          every ABI, no LTO (what a release ships; see FORK.md, terrain.57)
#   build-android.sh --abis "arm64-v8a x86_64"
#   build-android.sh --renderer vulkan  vulkan | opengl | multiBackend
#   build-android.sh --debug            Debug build type (unoptimized native code)
#   build-android.sh --out DIR          write somewhere other than dist-parchment/android (work in progress)
# Env: VERSION_NAME overrides the published version (default <platform/android/VERSION>-parchment.dev).
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
node "$root/scripts/parchment/check-glsl-ubo.mjs" --self-test
node "$root/scripts/parchment/check-glsl-ubo.mjs"
if command -v glslangValidator >/dev/null; then node "$root/scripts/parchment/validate-glsl-es.mjs"; fi
out="$root/dist-parchment/android"
renderer=opengl
buildtype=Release
abis=arm64-v8a
lto=false

while [[ $# -gt 0 ]]; do
  case "$1" in
    --renderer) renderer="$2"; shift 2 ;;
    --release) abis=all; shift ;;
    --abis) abis="$2"; shift 2 ;;
    --out) mkdir -p "$2" && out="$(cd "$2" && pwd)"; shift 2 ;;
    --debug) buildtype=Debug; shift ;;
    *) echo "usage: $0 [--release] [--renderer opengl|vulkan|multiBackend] [--abis arm64-v8a|all|...] [--debug] [--out DIR]" >&2; exit 1 ;;
  esac
done

export JAVA_HOME="${JAVA_HOME:-/Applications/Android Studio.app/Contents/jbr/Contents/Home}"
export ANDROID_HOME="${ANDROID_HOME:-$HOME/Library/Android/sdk}"
command -v ninja >/dev/null || { echo "ninja missing: brew install ninja ccache" >&2; exit 1; }

cd "$root"
git submodule update --init --recursive --jobs 8 >/dev/null

cd platform/android
[[ -f local.properties ]] || echo "sdk.dir=$ANDROID_HOME" > local.properties

version="${VERSION_NAME:-$(cat VERSION)-parchment.dev}"
buildtype_lower="$(echo "$buildtype" | tr '[:upper:]' '[:lower:]')"
variant="$(tr '[:lower:]' '[:upper:]' <<< "${renderer:0:1}")${renderer:1}$buildtype"

start=$SECONDS
./gradlew --parallel \
  -Pmapbox.buildtype="$buildtype_lower" -Pmaplibre.abis="$abis" -Pmaplibre.lto="$lto" -Pmaplibre.versionName="$version" \
  -PpublicationRepositoryUrl="file://$out/maven" \
  ":MapLibreAndroid:publish${variant}Publications"

mkdir -p "$out"
aar="$out/MapLibreAndroid-$renderer-$buildtype_lower.aar"
cp "MapLibreAndroid/build/outputs/aar/MapLibreAndroid-$renderer-$buildtype_lower.aar" "$aar"

echo "Built $variant ($abis) in $((SECONDS - start))s"
echo "  $aar ($(du -h "$aar" | cut -f1))"
echo "  Maven repo $out/maven: org.maplibre.gl:android-sdk-$renderer$([[ $buildtype == Debug ]] && echo -debug):$version"
