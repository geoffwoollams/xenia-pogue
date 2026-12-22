# xenia-pogue itself: added to xenia-edge's own build by patches/01-build.patch, in place of its app.
set(POGUE_OVERLAY_DEMO OFF)
add_subdirectory(${POGUE_OVERLAY} ${CMAKE_BINARY_DIR}/pogue-overlay)

add_executable(xenia-pogue
  ${CMAKE_CURRENT_LIST_DIR}/main.cc
  ${CMAKE_CURRENT_LIST_DIR}/games.cc
  ${CMAKE_CURRENT_LIST_DIR}/menu.cc
  ${CMAKE_CURRENT_LIST_DIR}/window.cc
)
target_compile_definitions(xenia-pogue PRIVATE XENIA_POGUE_VERSION="${XENIA_POGUE_VERSION}")
target_include_directories(xenia-pogue PRIVATE ${PROJECT_SOURCE_DIR}/third_party/rapidjson/include)
target_link_libraries(xenia-pogue PRIVATE
  xenia-apu xenia-apu-sdl xenia-base xenia-core xenia-cpu xenia-gpu xenia-gpu-vulkan
  xenia-helper-sdl xenia-hid xenia-hid-keyboard xenia-hid-sdl xenia-kernel
  xenia-patcher xenia-ui xenia-ui-vulkan xenia-vfs
  capstone fmt glslang-spirv imgui libavcodec libavutil mspack snappy xxhash pogue-overlay-sdl3 SDL3 X11 xcb X11-xcb
)
if(XE_TARGET_X86_64)
  target_link_libraries(xenia-pogue PRIVATE xenia-cpu-backend-x64)
else()
  target_link_libraries(xenia-pogue PRIVATE xenia-cpu-backend-a64)
endif()
target_link_options(xenia-pogue PRIVATE -static-libstdc++ -Wl,--gc-sections)
xe_target_defaults(xenia-pogue)
