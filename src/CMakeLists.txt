# xenia-pogue itself: added to xenia-edge's own build by patches/01-build.patch, in place of its app.
set(POGUE_OVERLAY_DEMO OFF)
add_subdirectory(${POGUE_OVERLAY} ${CMAKE_BINARY_DIR}/pogue-overlay)

set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/names.c PROPERTIES
  COMPILE_DEFINITIONS "NAMES_LIST=\"${CMAKE_CURRENT_LIST_DIR}/player_names.txt\""
  OBJECT_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/player_names.txt)
add_executable(xenia-pogue
  ${CMAKE_CURRENT_LIST_DIR}/main.cc
  ${CMAKE_CURRENT_LIST_DIR}/content.cc
  ${CMAKE_CURRENT_LIST_DIR}/crash.cc
  ${CMAKE_CURRENT_LIST_DIR}/finder.cc
  ${CMAKE_CURRENT_LIST_DIR}/peers.c
  ${CMAKE_CURRENT_LIST_DIR}/games.cc
  ${CMAKE_CURRENT_LIST_DIR}/menu.cc
  ${CMAKE_CURRENT_LIST_DIR}/names.c
  ${CMAKE_CURRENT_LIST_DIR}/watch.cc
  ${CMAKE_CURRENT_LIST_DIR}/window.cc
  ${CMAKE_CURRENT_LIST_DIR}/words.cc
)
target_compile_definitions(xenia-pogue PRIVATE XENIA_POGUE_VERSION="${XENIA_POGUE_VERSION}")
target_include_directories(xenia-pogue PRIVATE ${PROJECT_SOURCE_DIR}/third_party/rapidjson/include)
set(XENIA_POGUE_LIBRARIES
  xenia-apu xenia-apu-sdl xenia-base xenia-core xenia-cpu xenia-gpu xenia-gpu-vulkan
  xenia-helper-sdl xenia-hid xenia-hid-keyboard xenia-hid-sdl xenia-kernel
  xenia-patcher xenia-ui xenia-ui-vulkan xenia-vfs
  capstone fmt glslang-spirv imgui libavcodec libavutil mspack snappy xxhash pogue-overlay-sdl3 pogue-update SDL3 X11 xcb X11-xcb
)
if(XE_TARGET_X86_64)
  list(APPEND XENIA_POGUE_LIBRARIES xenia-cpu-backend-x64)
else()
  list(APPEND XENIA_POGUE_LIBRARIES xenia-cpu-backend-a64)
endif()
target_link_libraries(xenia-pogue PRIVATE ${XENIA_POGUE_LIBRARIES})
target_link_options(xenia-pogue PRIVATE -static-libstdc++ -Wl,--gc-sections)
xe_target_defaults(xenia-pogue)

add_executable(xenia-pogue-network-test EXCLUDE_FROM_ALL ${CMAKE_CURRENT_LIST_DIR}/../tests/network.cc
  ${CMAKE_CURRENT_LIST_DIR}/finder.cc ${CMAKE_CURRENT_LIST_DIR}/names.c ${CMAKE_CURRENT_LIST_DIR}/peers.c)
target_include_directories(xenia-pogue-network-test PRIVATE ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(xenia-pogue-network-test PRIVATE xenia-net xenia-base asio fmt mbedtls)
xe_target_defaults(xenia-pogue-network-test)

add_executable(xenia-pogue-names-test EXCLUDE_FROM_ALL ${CMAKE_CURRENT_LIST_DIR}/../tests/names.c
  ${CMAKE_CURRENT_LIST_DIR}/names.c)
target_include_directories(xenia-pogue-names-test PRIVATE ${CMAKE_CURRENT_LIST_DIR})
xe_target_defaults(xenia-pogue-names-test)

add_executable(xenia-pogue-lock-test EXCLUDE_FROM_ALL ${CMAKE_CURRENT_LIST_DIR}/../tests/lock.cc)
target_link_options(xenia-pogue-lock-test PRIVATE -static-libstdc++)
xe_target_defaults(xenia-pogue-lock-test)

add_executable(xenia-pogue-crash-test EXCLUDE_FROM_ALL ${CMAKE_CURRENT_LIST_DIR}/../tests/crash.cc
  ${CMAKE_CURRENT_LIST_DIR}/crash.cc)
target_include_directories(xenia-pogue-crash-test PRIVATE ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(xenia-pogue-crash-test PRIVATE xenia-base fmt)
target_link_options(xenia-pogue-crash-test PRIVATE -static-libstdc++)
xe_target_defaults(xenia-pogue-crash-test)

add_executable(xenia-pogue-files-test EXCLUDE_FROM_ALL ${CMAKE_CURRENT_LIST_DIR}/../tests/files.cc)
target_link_libraries(xenia-pogue-files-test PRIVATE ${XENIA_POGUE_LIBRARIES})
target_link_options(xenia-pogue-files-test PRIVATE -static-libstdc++ -Wl,--gc-sections)
xe_target_defaults(xenia-pogue-files-test)

add_executable(xenia-pogue-web-test EXCLUDE_FROM_ALL ${CMAKE_CURRENT_LIST_DIR}/../tests/web.cc)
target_link_libraries(xenia-pogue-web-test PRIVATE ${XENIA_POGUE_LIBRARIES})
target_link_options(xenia-pogue-web-test PRIVATE -static-libstdc++ -Wl,--gc-sections)
xe_target_defaults(xenia-pogue-web-test)

add_executable(xenia-pogue-players-test EXCLUDE_FROM_ALL ${CMAKE_CURRENT_LIST_DIR}/../tests/players.cc
  ${CMAKE_CURRENT_LIST_DIR}/menu.cc ${CMAKE_CURRENT_LIST_DIR}/watch.cc ${CMAKE_CURRENT_LIST_DIR}/window.cc)
target_link_libraries(xenia-pogue-players-test PRIVATE ${XENIA_POGUE_LIBRARIES})
target_link_options(xenia-pogue-players-test PRIVATE -static-libstdc++ -Wl,--gc-sections)
xe_target_defaults(xenia-pogue-players-test)
