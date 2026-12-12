#!/usr/bin/env bash
# Builds platform/node (mbgl.node) for Linux in Docker: OpenGL ES over EGL, Mesa llvmpipe at runtime.
#   build-node-linux.sh                     linux/arm64 (native on Apple silicon)
#   build-node-linux.sh --arch amd64        linux/amd64 (emulated on Apple silicon; native on an x86 host)
#   build-node-linux.sh --runtime           also build the runtime image parchment-render-base:<arch>
#   build-node-linux.sh --jobs N            parallel compile jobs (default 5)
# Env: DOCKER_CPUS (default 6), DOCKER_MEMORY (default 8g) cap the build container.
# Output: dist-parchment/node/linux-<arch>/lib/node-v127/mbgl.node (Node 22), plus index.js and package.json.
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
arch=arm64
runtime=false
jobs=5
while [[ $# -gt 0 ]]; do
  case "$1" in
    --arch) arch="$2"; shift 2 ;;
    --runtime) runtime=true; shift ;;
    --jobs) jobs="$2"; shift 2 ;;
    *) echo "usage: $0 [--arch arm64|amd64] [--runtime] [--jobs N]" >&2; exit 1 ;;
  esac
done

platform="linux/$arch"
image="parchment-node-builder:$arch"
volume="parchment-node-build-$arch"
out="$root/dist-parchment/node/linux-$arch"
ctx="$root/scripts/parchment/node-linux"

# A git worktree has no submodules of its own; borrow the main checkout's vendor/.
vendor="$root/vendor"
common="$(git -C "$root" rev-parse --path-format=absolute --git-common-dir)"
if [[ ! -f "$vendor/boost/README.md" ]]; then vendor="$(dirname "$common")/vendor"; fi
[[ -f "$vendor/boost/README.md" ]] || { echo "submodules missing: git submodule update --init --recursive" >&2; exit 1; }

docker build --platform "$platform" --target builder -t "$image" "$ctx"

docker run --rm --platform "$platform" \
  --cpus "${DOCKER_CPUS:-6}" --memory "${DOCKER_MEMORY:-8g}" \
  -v "$root:/src" -v "$vendor:/src/vendor:ro" -v "$volume:/build" \
  -w /src "$image" bash -euo pipefail -c "
    cmake -S /src -B /build -G Ninja \
      -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
      -DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=lld \
      -DCMAKE_CXX_FLAGS='-g0 -DEGL_NO_X11' -DCMAKE_C_FLAGS='-g0 -DEGL_NO_X11' \
      -DMLN_WITH_NODE=ON -DMLN_WITH_OPENGL=ON -DMLN_WITH_EGL=ON \
      -DMLN_WITH_X11=OFF -DMLN_WITH_WAYLAND=OFF -DMLN_WITH_GLFW=OFF -DMLN_WITH_TOOLS=OFF \
      -DMLN_WITH_WERROR=OFF >/dev/null
    cmake --build /build --target mbgl-node.abi-127 -j $jobs
    strip --strip-unneeded /src/platform/node/lib/*/mbgl.node
  "

rm -rf "$out" && mkdir -p "$out"
cp -R "$root/platform/node/lib" "$out/"
cp "$root/platform/node/index.js" "$root/platform/node/package.json" "$out/"
ls -l "$out"/lib/*/mbgl.node

if $runtime; then
  cp "$ctx/Dockerfile" "$out/Dockerfile"
  docker build --platform "$platform" --target runtime -t "parchment-render-base:$arch" "$out"
fi
