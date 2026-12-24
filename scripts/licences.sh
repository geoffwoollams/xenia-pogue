#!/bin/bash
# Print the licences of everything linked into xenia-pogue or built into it: a release's THIRD-PARTY.
# usage: scripts/licences.sh <tag> x86_64|aarch64    after scripts/build.sh
# Fails if one is missing. Adding a library: its folder in third_party and its licence's file go in the list.
set -euo pipefail
cd "$(dirname "$0")/.."
tp=upstream/xenia-edge/third_party arch=$2
# the assembler each makes its code with
case $arch in x86_64) build=release xbyak=xbyak ;; aarch64) build=release-aarch64 xbyak=xbyak_aarch64 ;; *) exit 2 ;; esac
show() { printf '\n======== %s\n\n' "$1"; cat; }

echo "What is in xenia-pogue besides its own code (COPYING, NOTICE) and xenia-edge's (LICENSE), and the licences it comes under.

FFmpeg and mspack are under the LGPL 2.1, and pogue-overlay under the LGPL 3. Their source is lgpl-sources.tar.xz in the same release, and
https://github.com/geoffwoollams/xenia-pogue at $1 has everything to build this program again with other versions of
them (scripts/build.sh).

microprofile, stb and Boost's context library's assembly have no file of their own here: the first two are in the public
domain, and the last has the Boost Software License, as asio has. The console's fonts are not in the program."
while read -r dir files; do
    [[ $dir != xbyak* || $dir == "$xbyak" ]] || continue
    for f in $files; do show "$dir: ${f##*/}" < "$tp/$dir/$f"; done
done <<'LIST'
asio LICENSE_1_0.txt COPYING
capstone LICENSES/LICENSE.TXT LICENSES/LICENSE_LLVM.TXT
cxxopts LICENSE
date LICENSE.txt
disruptorplus LICENSE.txt
FFmpeg LICENSE.md COPYING.LGPLv2.1
FidelityFX-CAS LICENSE.txt
FidelityFX-FSR license.txt
fmt LICENSE
fxaa LICENSE
glslang LICENSE.txt
half LICENSE.txt
imgui LICENSE.txt
llvm LICENSE.txt
mbedtls LICENSE
miniaudio LICENSE
mspack COPYING.LIB
pugixml LICENSE.md
rapidjson license.txt
snappy COPYING
SPIRV-Headers LICENSE
SPIRV-Tools LICENSE
tomlplusplus LICENSE
utfcpp LICENSE
Vulkan-Headers LICENSE.md LICENSES/MIT.txt LICENSES/Apache-2.0.txt
VulkanMemoryAllocator LICENSE.txt
xbyak COPYRIGHT
xbyak_aarch64 LICENSE
xxhash LICENSE
zarchive LICENSE
zlib-ng LICENSE.md
zstd LICENSE
LIST
scripts/sdl-licences.sh $tp/SDL3
sed -n '/^\/\*\*\*/,/\*\*\*\/$/p' $tp/renderdoc/renderdoc_app.h | show "renderdoc: renderdoc_app.h"
for f in NOTICE COPYING.LIB THIRD-PARTY.md core/fonts/OFL.txt; do show "pogue-overlay: ${f##*/}" < upstream/pogue-overlay/$f; done
for f in upstream/xenia-edge/assets/font/*-OFL.txt; do show "font: ${f##*/}" < "$f"; done
show "SDL_GameControllerDB: LICENSE" < upstream/SDL_GameControllerDB/LICENSE
docker run --rm --network none xenia-pogue-build cat /usr/share/doc/liblz4-dev/copyright | show "lz4: copyright"
docker run --rm --network none xenia-pogue-build cat /usr/share/doc/libstdc++-14-dev/copyright | show "libstdc++: copyright"

# everything that went into the build is either listed above or known not to need it
known=' CMakeFiles boost_context ffmpeg-xenia glslang-build-info mbedtls-xenia microprofile renderdoc SDL3 stb '
used=$(docker run --rm --network none -v "$PWD:$PWD:ro" -w "$PWD/build/$build" xenia-pogue-build ninja -t deps |
    grep -oP 'third_party/\K[^/ ]+(?=/)' | sort -u)
for d in $used; do
    [[ $known == *" $d "* ]] || grep -q "^$d " scripts/licences.sh || { echo "no licence listed for $d" >&2; exit 1; }
done
