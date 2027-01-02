#!/bin/bash
# Build what a xenia-pogue release publishes into dist/<tag>/, and write downloads_xenia.txt for it.
# usage: scripts/release.sh [--no-arm64] <tag>    on a clean checkout, tagged <tag>
# Then publish dist/<tag>/* as the GitHub release <tag> and commit downloads_xenia.txt.
set -euo pipefail
cd "$(dirname "$0")/.."
arm64=1; [ "${1:-}" != --no-arm64 ] || { arm64=; shift; }
arches="x86_64${arm64:+ aarch64}"
tag=$1 out=dist/$1
[ "$(git describe --tags --always --dirty)" = "$tag" ] || { echo "not a clean checkout of $tag" >&2; exit 1; }
[ -x upstream/pogue-overlay/update/release_deltas.py ] || { echo "upstream/pogue-overlay is too old: it has no update/release_deltas.py" >&2; exit 1; }
upstream/pogue-overlay/update/release_deltas.py --check || exit 1
scripts/prepare.sh
scripts/build.sh $arches
# for resolving crash reports later
scripts/keep-unstripped.sh "$tag" build/release/bin/Linux/xenia-pogue=xenia-pogue=dist/xenia-pogue \
    ${arm64:+build/release-aarch64/bin/Linux/xenia-pogue=aarch64/xenia-pogue=dist/xenia-pogue-aarch64}
declare -A program=([x86_64]=dist/xenia-pogue [aarch64]=dist/xenia-pogue-aarch64) entry=([x86_64]=runtime [aarch64]=runtime/arm64)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$out"
for arch in $arches; do
    in=$work/$arch
    mkdir "$in"
    cp "${program[$arch]}" "$in/xenia-pogue"
    cp LICENSE COPYING NOTICE "$in/"
    scripts/licences.sh "$tag" $arch > "$in/THIRD-PARTY"
    tar -C "$in" --owner=0 --group=0 --mtime=@0 --sort=name -cJf "$out/xenia-pogue-$arch.tar.xz" .
done
# the source of the LGPL parts, as they are built here
tar -C upstream/xenia-edge/third_party --owner=0 --group=0 --mtime=@0 --sort=name \
    -cJf "$out/lgpl-sources.tar.xz" FFmpeg ffmpeg-xenia mspack -C "$PWD/upstream" pogue-overlay
{
    sed -n '1,/^# ---- entries/p' downloads_xenia.txt
    echo
    for arch in $arches; do
        echo "${entry[$arch]} $tag $(sha256sum "$out/xenia-pogue-$arch.tar.xz" | cut -d' ' -f1) 0 https://github.com/geoffwoollams/xenia-pogue/releases/download/$tag/xenia-pogue-$arch.tar.xz"
    done
    grep -E '^(pogue-)?patches ' downloads_xenia.txt
} > "$work/list"
# the deltas from the release before, SHA256SUMS, and the list's lines about what is in each .xz
upstream/pogue-overlay/update/release_deltas.py xenia-pogue "$tag" "$out" xenia-pogue-x86_64.tar.xz ${arm64:+xenia-pogue-aarch64.tar.xz} --list "$work/list"
cp "$work/list" downloads_xenia.txt
ls -l "$out"
