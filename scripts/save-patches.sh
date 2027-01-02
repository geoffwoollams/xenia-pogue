#!/bin/bash
# Write the changes made in build/xenia-edge back to patches/ (scripts/prepare.sh throws them away otherwise).
set -euo pipefail
cd "$(dirname "$0")/.."
[ -d build/xenia-edge ] || { echo "no build/xenia-edge: scripts/prepare.sh makes it" >&2; exit 1; }
# upstream/xenia-edge, with the patch that goes before ours, in a repository that is gone again after this, to compare with
work=$(mktemp -d)
trap 'rm -rf "${work:?}"' EXIT
export GIT_DIR=$work/git GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_SYSTEM=/dev/null
git init -q --bare "$GIT_DIR"
echo '* -text' > "$GIT_DIR/info/attributes"
git --work-tree=upstream/xenia-edge add -Af
git apply --cached --whitespace=nowarn patches/00-other-xenias.patch
changes() { git --work-tree="$PWD/build/xenia-edge" -C build/xenia-edge -c core.abbrev=10 diff --no-color "$@"; }
save() { # <patch> <path>...
    changes -- "${@:2}" > "patches/$1"
}
save 01-build.patch CMakeLists.txt third_party/CMakeLists.txt src/xenia/CMakeLists.txt 'src/xenia/*/CMakeLists.txt'
save 02-input.patch 'src/xenia/hid/*.cc' 'src/xenia/hid/*.h'
save 07-pause.patch src/xenia/kernel/xthread.cc src/xenia/kernel/xthread.h src/xenia/kernel/guest_scheduler.cc src/xenia/kernel/guest_scheduler.h src/xenia/kernel/kernel_state.cc src/xenia/kernel/xnotifylistener.cc src/xenia/kernel/xnotifylistener.h src/xenia/gpu/command_processor.cc src/xenia/gpu/pm4_command_processor_implement.h src/xenia/base/clock.cc src/xenia/base/clock.h src/xenia/gpu/graphics_system.cc src/xenia/apu/sdl src/xenia/apu/audio_system.cc
save 08-title-bar.patch src/xenia/ui/presenter.cc src/xenia/ui/presenter.h
save 03-quiet.patch src/xenia/base ':!src/xenia/base/mutex.cc' ':!src/xenia/base/memory_posix.cc' ':!src/xenia/base/clock.*' ':!src/xenia/base/mapped_memory.h' src/xenia/cpu ':!src/xenia/cpu/lzx.cc' ':!src/xenia/cpu/xex_module.*' src/xenia/helper src/xenia/gpu/vulkan/vulkan_graphics_system.cc src/xenia/ui/vulkan src/xenia/kernel/xboxkrnl src/xenia/emulator.cc src/xenia/emulator.h
save 06-resolution.patch src/xenia/gpu/vulkan/vulkan_command_processor.cc
save 04-chosen-patches.patch src/xenia/patcher ':!src/xenia/patcher/CMakeLists.txt'
save 05-no-internet.patch 'src/xenia/kernel/xam/*.cc' ':!src/xenia/kernel/xam/content_manager.cc' ':!src/xenia/kernel/xam/user_tracker.cc' ':!src/xenia/kernel/xam/xam_state.cc' ':!src/xenia/kernel/xam/achievement_backends' ':!src/xenia/kernel/xam/xdbf' ':!src/xenia/kernel/xam/user_profile.cc' ':!src/xenia/kernel/xam/ui' ':!src/xenia/kernel/xam/achievement_manager.cc' ':!src/xenia/kernel/xam/avatar_pack.cc' ':!src/xenia/kernel/xam/xam_avatar.cc' ':!src/xenia/kernel/xam/apps/xgi_app.cc' src/xenia/kernel/xsocket.cc
save 11-player-name.patch src/xenia/kernel/xam/user_profile.h
save 09-system-link.patch 'src/xenia/net/*.cc' 'src/xenia/net/*.h'
save 10-framebuffers.patch src/xenia/gpu/edram_transfer_shader.cc src/xenia/gpu/edram_transfer_shader.h src/xenia/gpu/gpu_flags.cc src/xenia/gpu/gpu_flags.h src/xenia/gpu/vulkan/vulkan_render_target_cache.cc src/xenia/gpu/vulkan/vulkan_render_target_cache.h
save 12-damaged-files.patch src/xenia/base/mapped_memory.h src/xenia/cpu/lzx.cc src/xenia/cpu/xex_module.cc src/xenia/cpu/xex_module.h src/xenia/gpu/shader_storage.h src/xenia/kernel/user_module.cc src/xenia/kernel/util src/xenia/kernel/xam/xdbf src/xenia/kernel/xam/user_profile.cc src/xenia/kernel/xam/user_tracker.cc src/xenia/kernel/xam/xam_state.cc src/xenia/kernel/xam/xam_state.h src/xenia/kernel/xam/achievement_backends src/xenia/vfs
save 13-index-upload.patch src/xenia/gpu/vulkan/vulkan_primitive_processor.cc
save 15-kept-by-the-driver.patch src/xenia/gpu/vulkan/vulkan_pipeline_cache.cc src/xenia/gpu/vulkan/vulkan_pipeline_cache.h src/xenia/gpu/vulkan/vulkan_command_processor.h src/xenia/gpu/command_processor.h
save 16-reset-index.patch src/xenia/gpu/primitive_processor.cc src/xenia/gpu/primitive_processor.h
save 17-languages.patch src/xenia/ui/imgui_dialog.cc src/xenia/ui/imgui_drawer.cc src/xenia/ui/imgui_guest_notification.cc src/xenia/kernel/xam/xam_ui.h src/xenia/kernel/xam/ui src/xenia/kernel/xam/achievement_manager.cc
save 18-content-where-it-is.patch src/xenia/kernel/xam/content_manager.cc src/xenia/kernel/xam/content_manager.h
save 19-lock-owner.patch src/xenia/base/mutex.cc
save 20-large-pages.patch src/xenia/memory.cc
save 21-memory-for-the-gpu.patch src/xenia/memory.h src/xenia/base/memory_posix.cc src/xenia/gpu/vulkan/vulkan_shared_memory.cc src/xenia/gpu/vulkan/vulkan_shared_memory.h
save 22-streamed-memory.patch src/xenia/gpu/shared_memory.cc src/xenia/gpu/shared_memory.h
save 23-composed-picture-first.patch src/xenia/gpu/pipeline_creation_queue.h
save 24-left-off.patch src/xenia/kernel/xam/avatar_pack.cc src/xenia/kernel/xam/xam_avatar.cc src/xenia/kernel/xam/apps/xgi_app.cc src/xenia/kernel/voice_headset.cc
# nothing left out. (xenia-edge's own build changes this file of SDL's each time it is configured)
left=$(comm -23 <(changes --name-only -- . ':!third_party/SDL3/cmake/sdlcommands.cmake' | sort) <(sed -n 's|^diff --git a/.* b/||p' patches/*.patch | sort))
[ -z "$left" ] || { echo "in no patch: $left" >&2; exit 1; }
