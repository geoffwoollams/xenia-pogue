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
scripts/licences.sh "$tag" > "$work/xenia-pogue/THIRD-PARTY"
# the source of the LGPL parts, as they are built here
tar -C build/xenia-edge/third_party --exclude=.git --exclude=FFmpeg/tests --owner=0 --group=0 --mtime=@0 --sort=name \
    -cJf "$out/lgpl-sources.tar.xz" FFmpeg ffmpeg-xenia mspack -C "$PWD/build" --exclude=pogue-overlay/build pogue-overlay
tar -C "$work/xenia-pogue" --owner=0 --group=0 --mtime=@0 --sort=name -cJf "$out/xenia-pogue-x86_64.tar.xz" .
{
    sed -n '1,/^# ---- entries/p' downloads_xenia.txt
    echo
    echo "runtime $tag $(sha256sum "$out/xenia-pogue-x86_64.tar.xz" | cut -d' ' -f1) 0 https://github.com/geoffwoollams/xenia-pogue/releases/download/$tag/xenia-pogue-x86_64.tar.xz"
    grep '^patches ' downloads_xenia.txt
} > "$work/list"
cp "$work/list" downloads_xenia.txt
(cd "$out" && sha256sum -- *.tar.xz > SHA256SUMS && sha256sum -c --quiet SHA256SUMS)
ls -l "$out"
