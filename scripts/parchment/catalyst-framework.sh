#!/usr/bin/env bash
# Turns the retargeted macOS slice from build-ios.sh --maccatalyst into a Mac Catalyst framework, in place.
#   catalyst-framework.sh <MapLibre.framework> <Images.xcassets> <minimum iOS version>
set -euo pipefail

fw="$1"
catalog="$2"
min="$3"
name=MapLibre

[ "$(vtool -show-build "$fw/$name" | awk '/platform/ {print $2}')" = MACCATALYST ] ||
  { echo "$fw/$name is not a Mac Catalyst binary" >&2; exit 1; }

# The link resolves MetalKit and WebKit to the macOS stubs, which a Catalyst process can't load; their iOSSupport
# twins export the same symbols.
for lib in MetalKit WebKit; do
  install_name_tool -change "/System/Library/Frameworks/$lib.framework/Versions/A/$lib" \
    "/System/iOSSupport/System/Library/Frameworks/$lib.framework/Versions/A/$lib" "$fw/$name" 2>/dev/null
done
if otool -L "$fw/$name" | grep -qE '^[[:space:]]+/System/Library/Frameworks/(MetalKit|WebKit)\.'; then
  echo "MetalKit or WebKit still links the macOS framework" >&2; exit 1
fi

# rules_apple lays the slice out shallow, as on iOS; macOS only loads versioned bundles.
versions="$fw/Versions/A"
mkdir -p "$versions/Resources"
mv "$fw/$name" "$fw/Headers" "$fw/Modules" "$versions/"
for item in "$fw"/*; do
  [ "$(basename "$item")" = Versions ] || mv "$item" "$versions/Resources/"
done
ln -s A "$fw/Versions/Current"
for item in "$name" Headers Modules Resources; do ln -s "Versions/Current/$item" "$fw/$item"; done

# The catalog was compiled for AppKit; UIKit on the Mac reads its own variant.
xcrun actool --compile "$versions/Resources" --platform macosx --target-device mac --ui-framework-family uikit \
  --minimum-deployment-target "$min" --output-format human-readable-text --notices --warnings "$catalog" >/dev/null
