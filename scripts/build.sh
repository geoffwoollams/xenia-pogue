#!/bin/bash
# Build dist/xenia-pogue (x86_64) and dist/xenia-pogue-aarch64 (ARM64) in a container (docker/), so they run on glibc 2.35
# and later. The source is all here (upstream.txt): only the containers' own packages and slang's compiler are downloaded, once.
# usage: scripts/build.sh [--fast] [x86_64] [aarch64]    both, unless one is named
# --fast leaves out link-time optimisation, for trying a change. JOBS=N changes how many files are compiled at once.
set -euo pipefail
cd "$(dirname "$0")/.."
lto=ON kind=release
if [ "${1:-}" = --fast ]; then lto=OFF kind=fast; shift; fi
[ $# -gt 0 ] || set -- x86_64 aarch64
for arch; do [[ $arch =~ ^(x86_64|aarch64)$ ]] || { echo "no such architecture: $arch" >&2; exit 2; }; done
read -r _ _ commit < <(grep '^xenia-edge ' upstream.txt)
version=$(git describe --tags --always --dirty 2>/dev/null || echo dev)
[ -d build/xenia-edge ] || scripts/prepare.sh
docker build -q -t xenia-pogue-build docker >/dev/null
mkdir -p dist build/cargo
printf '[source.crates-io]\nreplace-with = "upstream"\n[source.upstream]\ndirectory = "%s"\n' "$PWD/upstream/crates" > build/cargo/config.toml

compile() { # IMAGE FOLDER TARGET [CMAKE OPTION]...
    local image=$1 out=$2 target=$3; shift 3
    mkdir -p "$out"
    cat > "$out/version.h.new" <<H
#pragma once
#define XE_BUILD_BRANCH "xenia-pogue"
#define XE_BUILD_COMMIT "$commit"
#define XE_BUILD_COMMIT_SHORT "${commit:0:9}"
#define XE_BUILD_DATE __DATE__
H
    cmp -s "$out/version.h.new" "$out/version.h" || cp "$out/version.h.new" "$out/version.h"
    inside "$image" "cmake -S build/xenia-edge -B $out -G Ninja -DCMAKE_BUILD_TYPE=Release -DXENIA_ENABLE_LTO=$lto \
        -DCMAKE_C_FLAGS=-ffile-prefix-map=$PWD/= -DCMAKE_CXX_FLAGS=-ffile-prefix-map=$PWD/= \
        -DXENIA_POGUE_SRC=$PWD/src -DPOGUE_OVERLAY=$PWD/upstream/pogue-overlay -DXENIA_POGUE_VERSION=$version $* > $out/cmake.log 2>&1 || { tail -40 $out/cmake.log; exit 1; }
    nice ninja ${JOBS:+-j $JOBS} -C $out $target"
}
inside() { # IMAGE COMMANDS
    docker run --rm --init --network none -u "$(id -u):$(id -g)" -e HOME=/tmp -e CARGO_HOME="$PWD/build/cargo" -e CARGO_NET_OFFLINE=true \
        -e RUSTFLAGS="--remap-path-prefix=$PWD/=" -v "$PWD:$PWD" -v "$PWD/upstream:$PWD/upstream:ro" -w "$PWD" "$1" bash -euo pipefail -c "export PATH=/opt/cargo/bin:\$PATH; $2"
}

finished() { # PROGRAM: no folder of whoever builds it may be in it
    local folder
    for folder in "$PWD" "${HOME%/}"; do
        if [ -n "$folder" ] && grep -aqF -- "$folder" "$1"; then
            echo "$1 has the path of a folder on this computer in it: $folder" >&2
            exit 1
        fi
    done
    ls -l "$1"
}

for arch; do
    if [ "$arch" = x86_64 ]; then
        # (tests/run.sh is for the quick build)
        [ $kind = fast ] && tests="xenia-pogue-network-test xenia-pogue-names-test xenia-pogue-files-test xenia-pogue-web-test xenia-pogue-players-test xenia-pogue-lock-test xenia-pogue-crash-test" || tests=
        compile xenia-pogue-build build/$kind "xenia-pogue $tests"
        inside xenia-pogue-build "llvm-strip-21 -o dist/xenia-pogue build/$kind/bin/Linux/xenia-pogue"
        finished dist/xenia-pogue
    else
        docker build -q -t xenia-pogue-build-arm64 docker/arm64 >/dev/null
        out=build/$kind-aarch64 image=xenia-pogue-build-arm64
        # what makes the shaders runs here, so it is the x86_64 build's
        compile xenia-pogue-build build/$kind xenia-shader-cc
        inside $image "nice cargo build --locked --release --lib ${JOBS:+-j $JOBS} --target aarch64-unknown-linux-gnu \
            --manifest-path upstream/pogue-overlay/core/Cargo.toml --target-dir $PWD/$out/cargo"
        compile $image $out xenia-pogue -DCMAKE_TOOLCHAIN_FILE="$PWD/docker/arm64/toolchain.cmake" \
            -DXENIA_HOST_SHADER_CC="$PWD/build/$kind/host_tools/xenia-shader-cc" \
            -DPOGUE_OVERLAY_LIBRARY="$PWD/$out/cargo/aarch64-unknown-linux-gnu/release/libpogue_overlay.a"
        inside $image "llvm-strip-21 -o dist/xenia-pogue-aarch64 $out/bin/Linux/xenia-pogue"
        finished dist/xenia-pogue-aarch64
    fi
done
