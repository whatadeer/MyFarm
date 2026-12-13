# MyFarm - raylib build (web via Emscripten, or native desktop).
#
# The 3DS build is the Makefile next to this file and is untouched by it:
# both compile the SAME source/core and source/scenes, and differ only in
# the platform backend (source/platform for 3DS, source/platform_raylib here).
#
# Generated inputs come from the asset step (tools/web_assets.py, run by
# build-web.ps1): MYFARM_GEN_DIR must hold atlas.h, atlas_rects.inc and an
# assets/ folder (atlas.png, sfx/*.pcm, font.ttf, icons).
#
#   web:      .\build-web.ps1             (Emscripten in a container)
#   desktop:  python tools/web_assets.py build-web/gen
#             cmake -S . -B build-desktop -DMYFARM_GEN_DIR=build-web/gen
#             cmake --build build-desktop
cmake_minimum_required(VERSION 3.20)
project(MyFarm C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(MYFARM_GEN_DIR "${CMAKE_SOURCE_DIR}/build-web/gen" CACHE PATH "Output of tools/web_assets.py")
get_filename_component(MYFARM_GEN_DIR "${MYFARM_GEN_DIR}" ABSOLUTE BASE_DIR "${CMAKE_SOURCE_DIR}")
if(NOT EXISTS "${MYFARM_GEN_DIR}/atlas.h")
    message(FATAL_ERROR "No generated assets in ${MYFARM_GEN_DIR} - run: python tools/web_assets.py ${MYFARM_GEN_DIR}")
endif()

include(FetchContent)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
if(EMSCRIPTEN)
    set(PLATFORM Web CACHE STRING "" FORCE)
endif()
FetchContent_Declare(raylib
    URL https://github.com/raysan5/raylib/archive/refs/tags/6.2.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(raylib)

file(GLOB MYFARM_CORE CONFIGURE_DEPENDS source/core/*.cpp)
file(GLOB MYFARM_SCENES CONFIGURE_DEPENDS source/scenes/*.cpp)
file(GLOB MYFARM_PLATFORM CONFIGURE_DEPENDS source/platform_raylib/*.cpp)

add_executable(myfarm ${MYFARM_CORE} ${MYFARM_SCENES} ${MYFARM_PLATFORM})
target_include_directories(myfarm PRIVATE source "${MYFARM_GEN_DIR}")
target_link_libraries(myfarm PRIVATE raylib)
if(NOT MSVC)
    target_compile_options(myfarm PRIVATE -Wall -Wextra)
endif()

if(EMSCRIPTEN)
    set_target_properties(myfarm PROPERTIES OUTPUT_NAME "index" SUFFIX ".html")
    target_link_options(myfarm PRIVATE
        -sUSE_GLFW=3
        -sALLOW_MEMORY_GROWTH=1
        -sSTACK_SIZE=1048576
        -sFORCE_FILESYSTEM=1
        -sEXPORTED_FUNCTIONS=_main,_myfarm_autosave,_myfarm_dev
        -sEXPORTED_RUNTIME_METHODS=ccall,HEAPF32
        -lidbfs.js
        "--preload-file=${MYFARM_GEN_DIR}/assets@/assets"
        "--shell-file=${CMAKE_SOURCE_DIR}/web/shell.html")
    set_property(TARGET myfarm APPEND PROPERTY LINK_DEPENDS "${CMAKE_SOURCE_DIR}/web/shell.html")
    # PWA bits beside index.html.
    add_custom_command(TARGET myfarm POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/web/manifest.webmanifest"
                "${CMAKE_SOURCE_DIR}/web/sw.js" "$<TARGET_FILE_DIR:myfarm>"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${MYFARM_GEN_DIR}/assets/icons"
                "$<TARGET_FILE_DIR:myfarm>/icons")
else()
    add_custom_command(TARGET myfarm POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${MYFARM_GEN_DIR}/assets"
                "$<TARGET_FILE_DIR:myfarm>/assets")
endif()
