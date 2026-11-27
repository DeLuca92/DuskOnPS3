cmake_minimum_required(VERSION 3.25)
if (NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "RelWithDebInfo" CACHE STRING "Build type" FORCE)
endif ()
project(tp_ps3 LANGUAGES C CXX)
if (NOT PS3)
    message(FATAL_ERROR "Configure with cmake/ps3-ppu.toolchain.cmake (tools/ps3_build.sh does this)")
endif ()

# Retail behaviour for out-of-bounds loops in the decompiled code (see DuskOnVita CMakeLists).
foreach (_lang C CXX)
    string(APPEND CMAKE_${_lang}_FLAGS " -fno-aggressive-loop-optimizations")
endforeach ()
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE OFF)
add_compile_options(-ffunction-sections -fdata-sections)

include(cmake/Deps.cmake)
include(cmake/DusklightSources.cmake)

# Milestone 0: every game TU compiles for powerpc64-ps3-elf.
add_custom_target(tp3_m0_game_libs DEPENDS tp3_game ${JSYSTEM_LIBRARIES})

# Milestone 1: whole-graph link with generated trap stubs -> SELF / PKG.
include(cmake/Ps3App.cmake)
