#!/bin/bash
# Build dist/xenia-pogue in a container (docker/Dockerfile), so it runs on glibc 2.35 and later.
# The source is all here (upstream.txt): only the container's own packages and slang's compiler are downloaded, once.
# usage: scripts/build.sh [--fast]    --fast leaves out link-time optimisation, for trying a change
# JOBS=N changes how many files are compiled at once.
set -euo pipefail
cd "$(dirname "$0")/.."
lto=ON out=build/release
if [ "${1:-}" = --fast ]; then lto=OFF out=build/fast; fi
read -r _ _ commit < <(grep '^xenia-edge ' upstream.txt)
version=$(git describe --tags --always --dirty 2>/dev/null || echo dev)
[ -d build/xenia-edge ] || scripts/prepare.sh
docker build -q -t xenia-pogue-build docker >/dev/null
mkdir -p $out dist build/cargo
printf '[source.crates-io]\nreplace-with = "upstream"\n[source.upstream]\ndirectory = "%s"\n' "$PWD/upstream/crates" > build/cargo/config.toml
cat > $out/version.h.new <<H
#pragma once
#define XE_BUILD_BRANCH "xenia-pogue"
#define XE_BUILD_COMMIT "$commit"
#define XE_BUILD_COMMIT_SHORT "${commit:0:9}"
#define XE_BUILD_DATE __DATE__
H
cmp -s $out/version.h.new $out/version.h || cp $out/version.h.new $out/version.h
docker run --rm --init --network none -u "$(id -u):$(id -g)" -e HOME=/tmp -e CARGO_HOME="$PWD/build/cargo" -e CARGO_NET_OFFLINE=true \
    -v "$PWD:$PWD" -v "$PWD/upstream:$PWD/upstream:ro" -w "$PWD" xenia-pogue-build bash -euo pipefail -c "
    export PATH=/opt/cargo/bin:\$PATH
    cmake -S build/xenia-edge -B $out -G Ninja -DCMAKE_BUILD_TYPE=Release -DXENIA_ENABLE_LTO=$lto \
        -DCMAKE_C_FLAGS=-ffile-prefix-map=$PWD/= -DCMAKE_CXX_FLAGS=-ffile-prefix-map=$PWD/= \
        -DXENIA_POGUE_SRC=$PWD/src -DPOGUE_OVERLAY=$PWD/upstream/pogue-overlay -DXENIA_POGUE_VERSION=$version > $out/cmake.log 2>&1 || { tail -40 $out/cmake.log; exit 1; }
    nice ninja ${JOBS:+-j $JOBS} -C $out xenia-pogue
    llvm-strip-21 -o dist/xenia-pogue $out/bin/Linux/xenia-pogue"
ls -l dist/xenia-pogue
