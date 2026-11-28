# Milestone 1: link the real game graph into a PS3 executable (after DuskOnVita's cmake/VitaApp.cmake, MIT).
#
#   tp3_link_probe   main + runtime + platform + game libraries, unresolved symbols allowed
#   gen_stubs.py     every strong undefined symbol -> named trap stub (or zeroed data)
#   duskonps3        same inputs + generated stubs, strict link -> SELF -> PKG
#
# The stub list (link_report.txt) is the measured porting backlog: what the PS3 build does not
# provide yet (SDL3, WebGPU, ImGui/RmlUi, ...). Reaching a stub stops the game with its name on
# screen and in the log.
include_guard(GLOBAL)
include(ps3-self)

# Version shown under the XMB icon and on the run log's first line: "v<milestone version> #<build>",
# the build being the repository's commit count (+ when built with uncommitted changes).
set(TP3_VERSION "0.2" CACHE STRING "DuskOnPS3 version (shown in the XMB title)")
execute_process(COMMAND git rev-list --count HEAD WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                OUTPUT_VARIABLE TP3_BUILD_NUMBER OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
execute_process(COMMAND git status --porcelain --untracked-files=no WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                OUTPUT_VARIABLE TP3_DIRTY OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if (NOT TP3_BUILD_NUMBER)
    set(TP3_BUILD_NUMBER "0")
endif ()
set(TP3_VERSION_STRING "v${TP3_VERSION} #${TP3_BUILD_NUMBER}")
if (TP3_DIRTY)
    string(APPEND TP3_VERSION_STRING "+")
endif ()
file(WRITE "${CMAKE_BINARY_DIR}/generated/tp3_version.h.tmp"
     "#pragma once\n#define TP3_VERSION_STRING \"${TP3_VERSION_STRING}\"\n")
file(COPY_FILE "${CMAKE_BINARY_DIR}/generated/tp3_version.h.tmp" "${CMAKE_BINARY_DIR}/generated/tp3_version.h"
     ONLY_IF_DIFFERENT)
message(STATUS "DuskOnPS3 ${TP3_VERSION_STRING}")
find_package(Python3 REQUIRED COMPONENTS Interpreter)

# Dusklight's own platform/UI layer (src/dusk) and its audio DSP emulation.
set(TP3_DUSK_AUDIO_FILES
        ${DUSK_ROOT}/src/dusk/audio/DuskAudioSystem.cpp
        ${DUSK_ROOT}/src/dusk/audio/JASCriticalSection.cpp
        ${DUSK_ROOT}/src/dusk/audio/DuskDsp.cpp
        ${DUSK_ROOT}/src/dusk/audio/Adpcm.cpp
        ${DUSK_ROOT}/src/dusk/audio/DspStub.cpp
        ${DUSK_ROOT}/src/dusk/imgui/ImGuiAudio.cpp)
# patches/dusklight/0004: the mods gfx service (WebGPU device access) is not built on the PS3.
list(REMOVE_ITEM DUSK_FILES "${DUSK_ROOT}/src/dusk/mods/svc/gfx.cpp")
# Desktop-only pieces that need libpng or zstd, which the PS3 build does not have: RmlUi runtime
# images, mod package manifests (mods are off) and ImGui state sharing (no ImGui). Their symbols
# become named trap stubs, so a call that does happen shows up in the log.
list(REMOVE_ITEM DUSK_FILES
        "${DUSK_ROOT}/src/dusk/ui/runtime_image.cpp"
        "${DUSK_ROOT}/src/dusk/mods/manifest.cpp"
        "${DUSK_ROOT}/src/dusk/imgui/ImGuiStateShare.cpp")
add_library(tp3_dusk STATIC ${DUSK_FILES} ${TP3_DUSK_AUDIO_FILES} ${CMAKE_SOURCE_DIR}/platform/ps3/dusk/mods_gfx_ps3.cpp
        ${CMAKE_SOURCE_DIR}/platform/ps3/dusk/manifest_ps3.cpp)
set_property(SOURCE ${CMAKE_SOURCE_DIR}/platform/ps3/dusk/manifest_ps3.cpp APPEND PROPERTY
        INCLUDE_DIRECTORIES ${CMAKE_SOURCE_DIR}/platform/ps3)
target_link_libraries(tp3_dusk PUBLIC tp3_game_headers)
target_precompile_headers(tp3_dusk PRIVATE
        "$<$<COMPILE_LANGUAGE:CXX>:${CMAKE_SOURCE_DIR}/platform/ps3/compat/tp3_prelude.h>"
        "$<$<COMPILE_LANGUAGE:CXX>:${DUSK_ROOT}/include/dusk_pch.hpp>")

add_subdirectory("${DUSK_ROOT}/libs/freeverb" "${CMAKE_BINARY_DIR}/_deps/freeverb" EXCLUDE_FROM_ALL)
include(cmake/PlatformLibs.cmake)

# GNU ld resolves static archives in one pass; the game, JSystem and platform libraries reference
# each other, so the whole set goes in one rescanned group.
set(CMAKE_CXX_LINK_GROUP_USING_RESCAN "LINKER:--start-group" "LINKER:--end-group")
set(CMAKE_CXX_LINK_GROUP_USING_RESCAN_SUPPORTED TRUE)
# Only this project's own archives go in the group; third-party ones (fmt, abseil, miniz, xxhash)
# come in through the header targets' usage requirements, and CMake rejects a library that is
# both in a group and a dependency of one of its members.
if (TP3_GX_RSX)
    set(TP3_GX_LIB tp3_gx_rsx)
endif ()
set(TP3_GAME_LINK "$<LINK_GROUP:RESCAN,tp3_game,tp3_dusk,${JSYSTEM_LIBRARIES},tp3_aurora,tp3_borealis,tp3_nod,tp3_runtime,${TP3_GX_LIB}>"
    tp3_aurora_mtx freeverb tp3_miniz tp3_xxhash fmt::fmt absl::flat_hash_map absl::btree)

set(TP3_MAIN_SOURCES ${CMAKE_SOURCE_DIR}/platform/ps3/main_ps3.cpp
        ${CMAKE_SOURCE_DIR}/platform/ps3/runtime/debug_keys.cpp)

add_executable(tp3_link_probe ${TP3_MAIN_SOURCES})
target_link_libraries(tp3_link_probe PRIVATE ${TP3_GAME_LINK} tp3_platform_headers)
target_include_directories(tp3_link_probe PRIVATE ${CMAKE_SOURCE_DIR}/platform/ps3)
target_link_options(tp3_link_probe PRIVATE -Wl,--unresolved-symbols=ignore-all -Wl,-q)

set(TP3_STUBS_C "${CMAKE_BINARY_DIR}/generated/tp3_stubs.c")
add_custom_command(
        OUTPUT "${TP3_STUBS_C}" "${CMAKE_BINARY_DIR}/link_report.txt"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/gen_stubs.py"
                --elf "$<TARGET_FILE:tp3_link_probe>"
                --nm "${PS3DEV}/ppu/bin/powerpc64-ps3-elf-nm"
                --readelf "${PS3DEV}/ppu/bin/powerpc64-ps3-elf-readelf"
                --cxxfilt "${PS3DEV}/ppu/bin/powerpc64-ps3-elf-c++filt"
                --out "${TP3_STUBS_C}" --report "${CMAKE_BINARY_DIR}/link_report.txt"
        DEPENDS tp3_link_probe "${CMAKE_SOURCE_DIR}/tools/gen_stubs.py"
        COMMENT "Generating trap stubs for unresolved symbols"
        VERBATIM)

add_executable(duskonps3 ${TP3_MAIN_SOURCES} "${TP3_STUBS_C}")
target_include_directories(duskonps3 PRIVATE "${CMAKE_BINARY_DIR}/generated")
target_include_directories(tp3_link_probe PRIVATE "${CMAKE_BINARY_DIR}/generated")
target_link_libraries(duskonps3 PRIVATE ${TP3_GAME_LINK} tp3_platform_headers)
target_include_directories(duskonps3 PRIVATE ${CMAKE_SOURCE_DIR}/platform/ps3)
ps3_add_self(duskonps3)
# The XMB icon: platform/ps3/pkg/ICON0.local.png when present (made locally from the player's own
# artwork, never committed), else PS3DK's default.
set(TP3_ICON_ARGS)
if (EXISTS "${CMAKE_SOURCE_DIR}/platform/ps3/pkg/ICON0.local.png")
    set(TP3_ICON_ARGS ICON "${CMAKE_SOURCE_DIR}/platform/ps3/pkg/ICON0.local.png")
endif ()
ps3_add_pkg(duskonps3
    APPID     "DUSK00001"
    CONTENTID "UP0001-DUSK00001_00-DUSKONPS3000000"
    TITLE     "DuskOnPS3 ${TP3_VERSION_STRING}"
    ${TP3_ICON_ARGS})
