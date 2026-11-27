# CMake toolchain file for the PS3 PPU (PS3DK: powerpc64-ps3-elf, GCC 16, ILP32, big-endian).
# PS3DEV must point at the toolchain root (the folder that holds ppu/).
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR ppc64)
set(PS3 ON)

if (NOT DEFINED ENV{PS3DEV} AND NOT PS3DEV)
    message(FATAL_ERROR "Set PS3DEV to the PS3DK toolchain root (holds ppu/bin)")
endif ()
if (NOT PS3DEV)
    set(PS3DEV "$ENV{PS3DEV}")
endif ()

set(CMAKE_C_COMPILER   "${PS3DEV}/ppu/bin/powerpc64-ps3-elf-gcc")
set(CMAKE_CXX_COMPILER "${PS3DEV}/ppu/bin/powerpc64-ps3-elf-g++")
set(CMAKE_AR           "${PS3DEV}/ppu/bin/powerpc64-ps3-elf-ar" CACHE FILEPATH "")
set(CMAKE_RANLIB       "${PS3DEV}/ppu/bin/powerpc64-ps3-elf-ranlib" CACHE FILEPATH "")

# No hosted link yet: try_compile builds static libraries only.
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(CMAKE_FIND_ROOT_PATH "${PS3DEV}/ppu/powerpc64-ps3-elf")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
