# What docker/Dockerfile has (its image is xenia-pogue-build), and the libraries of an ARM64 Ubuntu 22.04 beside its own:
# clang there builds for either.
FROM xenia-pogue-build
RUN sed -i 's/^deb http/deb [arch=amd64] http/' /etc/apt/sources.list /etc/apt/sources.list.d/llvm.list \
 && for s in jammy jammy-updates jammy-security; do \
        echo "deb [arch=arm64] http://ports.ubuntu.com/ubuntu-ports $s main universe"; done > /etc/apt/sources.list.d/arm64.list \
 && dpkg --add-architecture arm64 \
 && apt-get update && apt-get install -y --no-install-recommends \
    libstdc++-14-dev:arm64 libc6-dev:arm64 \
    libx11-dev:arm64 libx11-xcb-dev:arm64 libxcb1-dev:arm64 libxext-dev:arm64 libxrandr-dev:arm64 libxinerama-dev:arm64 \
    libxcursor-dev:arm64 libxi-dev:arm64 libxss-dev:arm64 libxtst-dev:arm64 libxfixes-dev:arm64 libxkbcommon-dev:arm64 \
    libwayland-dev:arm64 libegl-dev:arm64 libgl-dev:arm64 libdecor-0-dev:arm64 libasound2-dev:arm64 libpulse-dev:arm64 \
    libpipewire-0.3-dev:arm64 libudev-dev:arm64 libdbus-1-dev:arm64 libfontconfig1-dev:arm64 liblz4-dev:arm64 \
 && rm -rf /var/lib/apt/lists/*
ENV CARGO_TARGET_AARCH64_UNKNOWN_LINUX_GNU_LINKER=/usr/local/bin/clang-aarch64
RUN printf '#!/bin/sh\nexec clang-21 --target=aarch64-linux-gnu -fuse-ld=lld "$@"\n' > /usr/local/bin/clang-aarch64 \
 && chmod +x /usr/local/bin/clang-aarch64 \
 && rustup target add aarch64-unknown-linux-gnu && chmod -R a+rX /opt
