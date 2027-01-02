#!/bin/bash
# Lay a copy of upstream/xenia-edge into build/xenia-edge, with patches/ over it. Changes made there that
# scripts/save-patches.sh hasn't saved are lost. scripts/build.sh does this if there is no copy yet.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
new=$(mktemp -d "$PWD/build/xenia-edge.XXXXXX")
trap 'rm -rf "${new:?}"' EXIT
cp -r upstream/xenia-edge/. "$new/"
for p in patches/*.patch; do
    echo "== $p"
    # (as in a folder of its own: git apply passes over files outside the repository it is in without a word)
    GIT_CEILING_DIRECTORIES=$PWD/build git -C "$new" apply --whitespace=nowarn "$PWD/$p"
done
# In place of a header of Microsoft's
cp src/pe_image.h "$new/src/xenia/base/pe_image.h"
# In place of tables of the console's
cp src/avatar_skeleton.cc "$new/src/xenia/kernel/xam/"
# Scores are kept on this computer
cp src/leaderboard_store.h src/leaderboard_store.cc "$new/src/xenia/net/"
# What the windows say, in other languages
cp src/shown.h "$new/src/xenia/ui/shown.h"
# What its build puts into the program from these places. The picture of a profile without one:
mkdir -p "$new/assets/icon" "$new/assets/patches"
cp icons/*.png "$new/assets/icon/"
echo "None are built in" > "$new/assets/patches/README"
repos=$new/build/data_repos
mkdir -p "$repos/game-patches/patches" "$repos/xstorage"
cp -r upstream/SDL_GameControllerDB "$repos/"
# No game patches are built in: Pogue downloads them from their own repository
echo "Pogue downloads game patches itself" > "$repos/game-patches/patches/README"
echo '{"url":"","titles":{}}' > "$repos/xstorage/xstorage.json"
# only files that changed, so that what is built from the others stays
rsync -rlEc --delete "$new/" build/xenia-edge/
