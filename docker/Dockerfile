# Build environment for xenia-pogue: clang 21 on Ubuntu 22.04, so the program runs on glibc 2.35 and later (2022 on).
# libstdc++ 14 is linked statically.
FROM ubuntu:22.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates curl gnupg software-properties-common \
 && add-apt-repository -y ppa:ubuntu-toolchain-r/test \
 && curl -fsSL https://apt.llvm.org/llvm-snapshot.gpg.key -o /etc/apt/trusted.gpg.d/llvm.asc \
 && echo "deb http://apt.llvm.org/jammy/ llvm-toolchain-jammy-21 main" > /etc/apt/sources.list.d/llvm.list \
 && apt-get update && apt-get install -y --no-install-recommends \
    clang-21 lld-21 llvm-21 g++-14 ninja-build git python3 python3-pip pkg-config make patch xz-utils nasm \
    libx11-dev libx11-xcb-dev libxcb1-dev libxext-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev \
    libxss-dev libxtst-dev libxfixes-dev libxkbcommon-dev libwayland-dev wayland-protocols libegl-dev libgl-dev \
    libdecor-0-dev libasound2-dev libpulse-dev libpipewire-0.3-dev libudev-dev libdbus-1-dev \
    libfontconfig1-dev liblz4-dev \
 && pip3 install --no-cache-dir cmake==3.31.6 && rm -rf /var/lib/apt/lists/*
ENV CC=clang-21 CXX=clang++-21

# Rust, for pogue-overlay
ARG RUST=1.97.1
ENV RUSTUP_HOME=/opt/rustup CARGO_HOME=/opt/cargo PATH=/opt/cargo/bin:$PATH
ENV CARGO_TARGET_X86_64_UNKNOWN_LINUX_GNU_LINKER=clang-21
RUN curl -fsSL https://sh.rustup.rs | sh -s -- -y --profile minimal --default-toolchain $RUST && chmod -R a+rX /opt

# slang's compiler, for xenia-edge's shaders: a program that is only run here
RUN curl -fsSL -o /tmp/slang.tar.gz https://github.com/shader-slang/slang/releases/download/v2026.8/slang-2026.8-linux-x86_64.tar.gz \
 && echo "b23af8f2569e7961ca143c6ecd9abf6d7ac14a9bda739a1c6281694f774fa3eb  /tmp/slang.tar.gz" | sha256sum -c --quiet \
 && mkdir /opt/slang && tar -C /opt/slang -xf /tmp/slang.tar.gz && rm /tmp/slang.tar.gz && chmod -R a+rX /opt/slang
ENV SLANGC_PATH=/opt/slang/bin/slangc
