#!/bin/bash
# Write the changes made in build/xenia-edge back to patches/ (scripts/fetch.sh throws them away otherwise).
set -euo pipefail
cd "$(dirname "$0")/.."
save() { # <patch> <path>...
    git -C build/xenia-edge diff --no-color -- "${@:2}" > "patches/$1"
}
save 01-build.patch CMakeLists.txt third_party/CMakeLists.txt src/xenia/CMakeLists.txt 'src/xenia/*/CMakeLists.txt'
save 02-input.patch 'src/xenia/hid/*.cc' 'src/xenia/hid/*.h'
save 07-pause.patch src/xenia/kernel/guest_scheduler.cc src/xenia/base/clock.cc src/xenia/base/clock.h src/xenia/gpu/graphics_system.cc src/xenia/apu/sdl
save 08-title-bar.patch src/xenia/ui/presenter.cc src/xenia/ui/presenter.h
save 03-quiet.patch src/xenia/base ':!src/xenia/base/clock.*' src/xenia/cpu src/xenia/helper src/xenia/gpu/vulkan/vulkan_graphics_system.cc src/xenia/ui/vulkan src/xenia/kernel/xboxkrnl src/xenia/emulator.cc src/xenia/emulator.h
save 06-resolution.patch src/xenia/gpu/vulkan/vulkan_command_processor.cc
save 04-chosen-patches.patch 'src/xenia/patcher/*.cc'
save 05-no-internet.patch 'src/xenia/kernel/xam/*.cc' src/xenia/kernel/xsocket.cc
# nothing left out (the icons and the dashboard's patch are fetch.sh's)
left=$(comm -23 <(git -C build/xenia-edge diff --name-only | grep -vE '^assets/(icon|patches)/' | sort) \
    <(sed -n 's|^diff --git a/.* b/||p' patches/*.patch | sort))
[ -z "$left" ] || { echo "in no patch: $left" >&2; exit 1; }
