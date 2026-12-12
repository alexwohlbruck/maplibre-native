# Builder and runtime images for the headless Linux renderer (platform/node, EGL on Mesa llvmpipe).
ARG UBUNTU=ubuntu:24.04
ARG NODE_VERSION=22.21.1

FROM ${UBUNTU} AS builder
ARG NODE_VERSION
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      ca-certificates curl xz-utils git clang lld cmake ninja-build pkg-config python3 \
      libcurl4-openssl-dev libuv1-dev libpng-dev libjpeg-turbo8-dev libwebp-dev libicu-dev libsqlite3-dev \
      libegl-dev libgles-dev libopengl-dev \
    && rm -rf /var/lib/apt/lists/*
RUN arch=$(uname -m | sed 's/aarch64/arm64/;s/x86_64/x64/') \
    && curl -fsSL "https://nodejs.org/dist/v${NODE_VERSION}/node-v${NODE_VERSION}-linux-${arch}.tar.xz" \
       | tar -xJ -C /usr/local --strip-components=1

FROM ${UBUNTU} AS runtime
ARG NODE_VERSION
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      ca-certificates curl xz-utils \
      libegl1 libegl-mesa0 libgles2 libopengl0 libgl1-mesa-dri libgbm1 \
      libcurl4t64 libuv1t64 libpng16-16t64 libjpeg-turbo8 libwebp7 libicu74 libsqlite3-0 \
    && arch=$(uname -m | sed 's/aarch64/arm64/;s/x86_64/x64/') \
    && curl -fsSL "https://nodejs.org/dist/v${NODE_VERSION}/node-v${NODE_VERSION}-linux-${arch}.tar.xz" \
       | tar -xJ -C /usr/local --strip-components=1 --exclude='*/include' --exclude='*/share' \
    && apt-get purge -y xz-utils && apt-get autoremove -y && rm -rf /var/lib/apt/lists/*
ENV EGL_PLATFORM=surfaceless \
    LIBGL_ALWAYS_SOFTWARE=1 \
    GALLIUM_DRIVER=llvmpipe
WORKDIR /render
COPY lib/ /render/node_modules/@maplibre/maplibre-gl-native/lib/
COPY index.js package.json /render/node_modules/@maplibre/maplibre-gl-native/
