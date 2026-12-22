#!/bin/bash
# Get the xenia-edge commit upstream.txt names into build/xenia-edge, with the submodules a Linux build without its
# window uses, lay patches/ over it, and add what its build expects to find: a shader compiler, controller mappings and
# our logo.
set -euo pipefail
cd "$(dirname "$0")/.."
read -r url commit < <(grep xenia-edge.git upstream.txt)
src=build/xenia-edge
if [ ! -d $src/.git ]; then
    mkdir -p $src
    git -C $src init -q
    git -C $src remote add origin "$url"
fi
git -C $src cat-file -e "$commit^{commit}" 2>/dev/null || git -C $src fetch -q --depth 1 origin "$commit"
git -C $src checkout -q --force "$commit"
git -C $src clean -qfd -e build
skip='wxWidgets|MoltenVK|SPIRV-Cross|cereal|spirv2air|metal-cpp|DirectX-Headers|discord-rpc|catch'
grep -oP 'path = \K.+' $src/.gitmodules | grep -vE "third_party/($skip)\$" |
    xargs git -C $src submodule update --init --force --depth 1 -j8
for p in patches/*.patch; do
    [ -e "$p" ] || continue
    echo "== $p"
    git -C $src apply --whitespace=nowarn "$PWD/$p"
done

# pogue-overlay: a commit, or "folder" for one beside this one (POGUE_OVERLAY names another)
read -r url commit < <(grep pogue-overlay upstream.txt | grep -v '^#')
if [ "$commit" = folder ]; then
    # only files that changed, so that what is built from the others stays
    mkdir -p build/pogue-overlay
    rsync -a --delete --exclude=/build --exclude=/core/target --exclude=/dist --exclude=.git "${POGUE_OVERLAY:-$url}/" build/pogue-overlay/
else
    [ -d build/pogue-overlay/.git ] || { rm -rf build/pogue-overlay; git init -q build/pogue-overlay; }
    git -C build/pogue-overlay fetch -q --depth 1 "$url" "$commit"
    git -C build/pogue-overlay checkout -q --force "$commit"
fi

get() { # <url> <sha256> <file>
    [ -f "$3" ] && echo "$2  $3" | sha256sum -c --quiet 2>/dev/null && return
    mkdir -p "$(dirname "$3")"
    curl -fsSL -o "$3" "$1"
    echo "$2  $3" | sha256sum -c --quiet
}
get https://github.com/shader-slang/slang/releases/download/v2026.8/slang-2026.8-linux-x86_64.tar.gz \
    b23af8f2569e7961ca143c6ecd9abf6d7ac14a9bda739a1c6281694f774fa3eb build/dl/slang.tar.gz
if [ ! -x $src/.slang/2026.8/bin/slangc ]; then
    mkdir -p $src/.slang/2026.8
    tar -C $src/.slang/2026.8 -xf build/dl/slang.tar.gz
fi
repos=$src/build/data_repos
get https://raw.githubusercontent.com/mdqinc/SDL_GameControllerDB/3fcd764d7663159540146fc2840e044938581c1e/gamecontrollerdb.txt \
    701c4f7ecb5d00a5cb40129aeb225601a1028868e94fa69c6d06d58b5ead322a $repos/SDL_GameControllerDB/gamecontrollerdb.txt
# Game patches have no licence, so none are built in: Pogue downloads them from their own repository
mkdir -p $repos/game-patches/patches $repos/xstorage
echo "Pogue downloads game patches itself" > $repos/game-patches/patches/README
echo '{"url":"","titles":{}}' > $repos/xstorage/xstorage.json
# xenia-edge's own patch is for the console's dashboard, and holds a script of Microsoft's
rm -f $src/assets/patches/*
echo "None are built in" > $src/assets/patches/README
# The picture of a profile without one
rm -f $src/assets/icon/*.png
cp icons/*.png $src/assets/icon/
