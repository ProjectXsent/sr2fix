cmake_minimum_required(VERSION 3.16)
project(sr2fix C CXX RC)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "Soul Reaver 2 is 32-bit: configure with -A Win32")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
cmake_policy(SET CMP0091 NEW)

# SDL3. SR2FIX_SDL3 picks how it is linked:
#   AUTO    static; if the SDL3 source can't be had (offline, no git), the VC package instead
#   STATIC  built into d3d8.dll (-DSDL3_SOURCE_DIR=<path> uses a local checkout)
#   SHARED  the prebuilt package in external/SDL3-VC (or -DSDL3_VC_DIR=<path>); needs SDL3.dll
set(SR2FIX_SDL3 SHARED CACHE STRING "How to link SDL3: AUTO, STATIC or SHARED")
set_property(CACHE SR2FIX_SDL3 PROPERTY STRINGS AUTO STATIC SHARED)
set(SDL3_VC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/SDL3-VC" CACHE PATH "SDL3 VC development package")
set(SDL3_REPOSITORY https://github.com/libsdl-org/SDL.git)
set(SDL3_TAG release-3.4.18)

# The package, either directly in SDL3_VC_DIR or in an SDL3-x.y.z folder inside it.
file(GLOB sdl3_vc_configs
  "${SDL3_VC_DIR}/cmake/SDL3Config.cmake"
  "${SDL3_VC_DIR}/*/cmake/SDL3Config.cmake")

set(sdl3_link ${SR2FIX_SDL3})
if(sdl3_link STREQUAL "AUTO")
  set(sdl3_link STATIC)
  if(sdl3_vc_configs AND NOT SDL3_SOURCE_DIR AND NOT EXISTS "${CMAKE_BINARY_DIR}/_deps/sdl3-src/CMakeLists.txt")
    execute_process(COMMAND git ls-remote --exit-code ${SDL3_REPOSITORY} ${SDL3_TAG}
                    RESULT_VARIABLE sdl3_reachable OUTPUT_QUIET ERROR_QUIET TIMEOUT 20)
    if(NOT sdl3_reachable STREQUAL "0")
      set(sdl3_link SHARED)
      message(WARNING "Can't download the SDL3 source: linking to the package in ${SDL3_VC_DIR} instead.")
    endif()
  endif()
endif()

if(sdl3_link STREQUAL "SHARED")
  if(NOT sdl3_vc_configs)
    message(FATAL_ERROR "No cmake/SDL3Config.cmake under ${SDL3_VC_DIR}")
  endif()
  list(GET sdl3_vc_configs 0 sdl3_config)
  get_filename_component(SDL3_DIR "${sdl3_config}" DIRECTORY)
  find_package(SDL3 REQUIRED CONFIG COMPONENTS SDL3-shared PATHS "${SDL3_DIR}" NO_DEFAULT_PATH)
  set(sdl3_target SDL3::SDL3-shared)
else()
  include(FetchContent)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  foreach(subsystem AUDIO RENDER CAMERA GPU)
    set(SDL_${subsystem} OFF CACHE BOOL "" FORCE)
  endforeach()
  if(SDL3_SOURCE_DIR)
    add_subdirectory(${SDL3_SOURCE_DIR} sdl3 EXCLUDE_FROM_ALL)
  else()
    FetchContent_Declare(SDL3 GIT_REPOSITORY ${SDL3_REPOSITORY} GIT_TAG ${SDL3_TAG} GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(SDL3)
  endif()
  set(sdl3_target SDL3::SDL3-static)
endif()
message(STATUS "sr2fix: SDL3 linked ${sdl3_link}")

set(D8 external/d3d8to9/source)
add_library(sr2fix SHARED
  src/dllmain.cpp
  src/patches.cpp
  src/dialog.cpp
  src/settings.cpp
  src/video.cpp
  src/frame.cpp
  src/graphics.cpp
  src/window.cpp
  src/culling.cpp
  src/hud.cpp
  src/extras.cpp
  src/extra_menu.cpp
  src/camera.cpp
  src/splash.cpp
  src/smaa.cpp
  src/postfx.cpp
  src/input/dinput_sdl3.cpp
  src/input/sdlpad.cpp
  src/input/input_hook.cpp
  src/input/menu_input.cpp
  ${D8}/d3d8to9.cpp
  ${D8}/d3d8to9_base.cpp
  ${D8}/d3d8to9_device.cpp
  ${D8}/d3d8to9_index_buffer.cpp
  ${D8}/d3d8to9_surface.cpp
  ${D8}/d3d8to9_swap_chain.cpp
  ${D8}/d3d8to9_texture.cpp
  ${D8}/d3d8to9_vertex_buffer.cpp
  ${D8}/d3d8to9_volume.cpp
  ${D8}/d3d8types.cpp
  ${D8}/interface_query.cpp
  res/sr2fix.rc
  res/sr2fix.def)

set_target_properties(sr2fix PROPERTIES PREFIX "" OUTPUT_NAME d3d8)
target_include_directories(sr2fix PRIVATE src ${D8})
target_compile_definitions(sr2fix PRIVATE $<$<CONFIG:Release,MinSizeRel>:D3D8TO9NOLOG>)
target_link_libraries(sr2fix PRIVATE ${sdl3_target} d3d9 user32 advapi32)
if(sdl3_link STREQUAL "SHARED")
  # d3d8.dll won't load without SDL3.dll: keep a copy next to it
  add_custom_command(TARGET sr2fix POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL3::SDL3-shared> $<TARGET_FILE_DIR:sr2fix>)
endif()
if(MINGW)
  target_link_options(sr2fix PRIVATE -static -Wl,--enable-stdcall-fixup)
endif()
