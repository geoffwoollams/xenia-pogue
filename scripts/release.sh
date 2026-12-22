#!/bin/bash
# Build what a xenia-pogue release publishes into dist/<tag>/, and write downloads_xenia.txt for it.
# usage: scripts/release.sh <tag>    on a clean checkout, tagged <tag>
# Then publish dist/<tag>/* as the GitHub release <tag> and commit downloads_xenia.txt.
set -euo pipefail
cd "$(dirname "$0")/.."
tag=$1 out=dist/$1
[ "$(git describe --tags --always --dirty)" = "$tag" ] || { echo "not a clean checkout of $tag" >&2; exit 1; }
scripts/fetch.sh
scripts/build.sh
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$out" "$work/xenia-pogue"
cp dist/xenia-pogue LICENSE COPYING NOTICE "$work/xenia-pogue/"
# the licences of what is linked into it (Boost's context library has asio's; microprofile and stb are in the public domain)
for d in asio capstone cxxopts date disruptorplus FFmpeg FidelityFX-CAS FidelityFX-FSR fmt fxaa glslang \
         half imgui mbedtls mspack pugixml rapidjson SDL3 snappy SPIRV-Headers SPIRV-Tools stb tomlplusplus \
         utfcpp Vulkan-Headers VulkanMemoryAllocator xbyak xxhash zarchive zlib-ng zstd; do
    for f in build/xenia-edge/third_party/$d/{LICENSE,LICENSE.txt,LICENSE.md,LICENSE.TXT,LICENSE_1_0.txt,COPYING,COPYING.LGPLv2.1,COPYING.LIB,license.txt}; do
        [ -f "$f" ] && printf '\n======== %s: %s\n\n' "$d" "${f##*/}" && cat "$f"
    done
done > "$work/xenia-pogue/THIRD-PARTY" || true
{ printf '\n======== lz4: copyright\n\n'; docker run --rm xenia-pogue-build cat /usr/share/doc/liblz4-dev/copyright; } >> "$work/xenia-pogue/THIRD-PARTY"
echo "
FFmpeg and mspack are under the LGPL: https://github.com/geoffwoollams/xenia-pogue at $tag has everything to build this
program again with other versions of them (README.md, Building)." >> "$work/xenia-pogue/THIRD-PARTY"
tar -C "$work/xenia-pogue" --owner=0 --group=0 --mtime=@0 --sort=name -cJf "$out/xenia-pogue-x86_64.tar.xz" .
{
    sed -n '1,/^# ---- entries/p' downloads_xenia.txt
    echo
    echo "runtime $tag $(sha256sum "$out/xenia-pogue-x86_64.tar.xz" | cut -d' ' -f1) 0 https://github.com/geoffwoollams/xenia-pogue/releases/download/$tag/xenia-pogue-x86_64.tar.xz"
    grep '^patches ' downloads_xenia.txt
} > "$work/list"
cp "$work/list" downloads_xenia.txt
(cd "$out" && sha256sum -- *.tar.xz > SHA256SUMS)
ls -l "$out"
