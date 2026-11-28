# The platform layers Dusklight runs on, built from the pinned submodules for the PS3. Source lists
# mirror upstream's own CMake (extern/borealis/CMakeLists.txt, extern/aurora/cmake/aurora_<module>.cmake)
# as DuskOnVita's cmake/PlatformLibs.cmake (MIT) selects them; where the PS3 needs a different
# implementation, the replacement lives in platform/ps3/ and says why at its top.
#
#   tp3_nod        nod C API subset on GCM/ISO, CISO and GCZ images (platform/ps3/disc, from DuskOnVita)
#   tp3_borealis   log, io, data, cli, task, url, presentation, disc, file_select; http/ws/update with
#                  no backend; discord and sentry off; crash is a PS3 no-op
#   tp3_aurora     core with platform/ps3/aurora replacing lib/aurora.cpp and lib/window.cpp (no SDL
#                  window); OS, VI, PAD, SI, CARD, THP, DVD; GX frontend, FIFO, command processor, GD;
#                  null gfx (milestone 1)
include_guard(GLOBAL)

set(BOREALIS_ROOT "${DUSK_ROOT}/extern/borealis")
set(AURORA_ROOT "${DUSK_ROOT}/extern/aurora")
set(TP3_NOD_INCLUDE "${TP3_DEPS_DIR}/nodheaders/nod-ffi/include")
set(TP3_PLATFORM "${CMAKE_SOURCE_DIR}/platform/ps3")

add_library(tp3_platform_headers INTERFACE)
target_include_directories(tp3_platform_headers INTERFACE
        "${BOREALIS_ROOT}/include"
        "${CMAKE_BINARY_DIR}/generated"
        "${AURORA_ROOT}/include"
        "${TP3_NOD_INCLUDE}"
        "${TP3_DEPS_DIR}/dawnheaders/include")
target_include_directories(tp3_platform_headers SYSTEM INTERFACE "${TP3_DEPS_DIR}/sdl3/include")
target_compile_definitions(tp3_platform_headers INTERFACE
        BOREALIS_BUILD_TYPE="$<IF:$<BOOL:$<CONFIG>>,$<CONFIG>,None>"
        BOREALIS_HAS_SENTRY=0 BOREALIS_HAS_DISCORD=0 TARGET_PS3=1)
target_link_libraries(tp3_platform_headers INTERFACE
        tp3_tracy tp3_json tp3_cxxopts tp3_xxhash fmt::fmt absl::flat_hash_map absl::btree)
target_compile_options(tp3_platform_headers INTERFACE -fsigned-char
        $<$<COMPILE_LANGUAGE:CXX>:-Wno-template-body> $<$<COMPILE_LANGUAGE:CXX>:-Wno-deprecated-declarations>)

# --- PS3 runtime: log, display, stub trap ---
add_library(tp3_runtime STATIC
        ${TP3_PLATFORM}/runtime/log.cpp
        ${TP3_PLATFORM}/runtime/screen.cpp
        ${TP3_PLATFORM}/runtime/stub_trap.cpp
        ${TP3_PLATFORM}/runtime/watchdog.cpp
        ${TP3_PLATFORM}/compat/sdl_ps3.cpp
        ${TP3_PLATFORM}/compat/sdl_ps3_rest.cpp
        ${TP3_PLATFORM}/compat/pad_ps3.cpp
        ${TP3_PLATFORM}/compat/newlib_gaps.c)
target_include_directories(tp3_runtime PUBLIC "${TP3_PLATFORM}")
target_include_directories(tp3_runtime SYSTEM PRIVATE "${TP3_DEPS_DIR}/sdl3/include")
target_compile_options(tp3_runtime PRIVATE -Wno-deprecated-declarations)
target_link_libraries(tp3_runtime PUBLIC rsx gcm_sys io audio sysutil sysmodule lv2 rt m)
# compat/newlib_gaps.c: threads created without a stack size get 512 KiB instead of 64 KiB.
target_link_options(tp3_runtime INTERFACE -Wl,--wrap=pthread_create)

# --- nod (disc reader) ---
add_library(tp3_nod STATIC ${TP3_PLATFORM}/disc/gcm_nod.cpp ${TP3_PLATFORM}/disc/disc_locate.cpp)
target_include_directories(tp3_nod PUBLIC "${TP3_NOD_INCLUDE}" PRIVATE "${TP3_PLATFORM}")
target_link_libraries(tp3_nod PRIVATE tp3_miniz)

# --- Borealis ---
add_library(tp3_borealis STATIC
        ${BOREALIS_ROOT}/src/log.cpp
        ${BOREALIS_ROOT}/src/io.cpp
        ${BOREALIS_ROOT}/src/data.cpp
        ${BOREALIS_ROOT}/src/cli.cpp
        ${BOREALIS_ROOT}/src/task.cpp
        ${BOREALIS_ROOT}/src/url.cpp
        ${BOREALIS_ROOT}/src/presentation.cpp
        ${BOREALIS_ROOT}/src/disc.cpp
        ${BOREALIS_ROOT}/src/file_select/file_select.cpp
        ${BOREALIS_ROOT}/src/http.cpp
        ${BOREALIS_ROOT}/src/http_download.cpp
        ${BOREALIS_ROOT}/src/http/no_backend.cpp
        ${BOREALIS_ROOT}/src/ws.cpp
        ${BOREALIS_ROOT}/src/ws/no_backend.cpp
        ${BOREALIS_ROOT}/src/update/github.cpp
        ${BOREALIS_ROOT}/src/update/version.cpp
        ${BOREALIS_ROOT}/src/sentry.cpp
        ${BOREALIS_ROOT}/src/sentry_config.cpp
        ${BOREALIS_ROOT}/src/discord/stub.cpp
        ${TP3_PLATFORM}/borealis/net_ps3.cpp
        ${TP3_PLATFORM}/borealis/crash_ps3.cpp)
target_include_directories(tp3_borealis PRIVATE "${BOREALIS_ROOT}/src")
target_link_libraries(tp3_borealis PUBLIC tp3_platform_headers PRIVATE tp3_nod)

# --- Aurora's matrix library (plain C) ---
add_library(tp3_aurora_mtx STATIC
        ${AURORA_ROOT}/lib/dolphin/mtx/mtx.c
        ${AURORA_ROOT}/lib/dolphin/mtx/mtxstack.c
        ${AURORA_ROOT}/lib/dolphin/mtx/mtxvec.c
        ${AURORA_ROOT}/lib/dolphin/mtx/mtx44.c
        ${AURORA_ROOT}/lib/dolphin/mtx/vec.c
        ${AURORA_ROOT}/lib/dolphin/mtx/quat.c)
target_include_directories(tp3_aurora_mtx PUBLIC "${AURORA_ROOT}/include")
target_compile_definitions(tp3_aurora_mtx PRIVATE MTX_USE_PS=1)

# --- Aurora ---
add_library(tp3_aurora STATIC
        # core (aurora_core.cmake minus lib/aurora.cpp, lib/window.cpp and the WebGPU/ImGui/RmlUi renderers)
        ${AURORA_ROOT}/lib/device.cpp
        ${AURORA_ROOT}/lib/input.cpp
        ${AURORA_ROOT}/lib/io.cpp
        ${AURORA_ROOT}/lib/logging.cpp
        ${AURORA_ROOT}/lib/system_info.cpp
        ${AURORA_ROOT}/lib/thread.cpp
        ${AURORA_ROOT}/lib/time.cpp
        ${TP3_PLATFORM}/aurora/aurora_ps3.cpp
        ${TP3_PLATFORM}/aurora/window_ps3.cpp
        ${TP3_PLATFORM}/aurora/ui_absent.cpp
        # os
        ${AURORA_ROOT}/lib/dolphin/os/OSInit.cpp
        ${AURORA_ROOT}/lib/dolphin/os/OSCache.cpp
        ${AURORA_ROOT}/lib/dolphin/os/OSMemory.cpp
        ${AURORA_ROOT}/lib/dolphin/os/OSBootInfo.cpp
        ${AURORA_ROOT}/lib/dolphin/os/OSTime.cpp
        ${AURORA_ROOT}/lib/dolphin/os/OSArena.cpp
        ${AURORA_ROOT}/lib/dolphin/os/OSAlloc.cpp
        ${AURORA_ROOT}/lib/dolphin/os/OSAddress.cpp
        ${AURORA_ROOT}/lib/dolphin/os/OSReport.cpp
        ${AURORA_ROOT}/lib/dolphin/AR.cpp
        # vi, pad, si, thp
        ${AURORA_ROOT}/lib/dolphin/vi/vi.cpp
        ${AURORA_ROOT}/lib/dolphin/pad/pad.cpp
        ${AURORA_ROOT}/lib/dolphin/si/si.cpp
        ${AURORA_ROOT}/lib/dolphin/thp/THPAudio.cpp
        ${AURORA_ROOT}/lib/dolphin/thp/THPDec.cpp
        # card
        ${AURORA_ROOT}/lib/card/BlockAllocationTable.cpp
        ${AURORA_ROOT}/lib/card/CardRawFile.cpp
        ${AURORA_ROOT}/lib/card/CardGciFolder.cpp
        ${AURORA_ROOT}/lib/card/Directory.cpp
        ${AURORA_ROOT}/lib/card/DolphinCardPath.cpp
        ${AURORA_ROOT}/lib/card/File.cpp
        ${AURORA_ROOT}/lib/card/FileIO.cpp
        ${AURORA_ROOT}/lib/card/SRAM.cpp
        ${AURORA_ROOT}/lib/card/Util.cpp
        ${AURORA_ROOT}/lib/dolphin/card.cpp
        # dvd
        ${AURORA_ROOT}/lib/dolphin/dvd/dvd.cpp
        ${AURORA_ROOT}/lib/dolphin/dvd/fst.cpp
        # GX frontend, FIFO, command processor, registers, display lists
        ${AURORA_ROOT}/lib/dolphin/gx/GXBump.cpp
        ${AURORA_ROOT}/lib/dolphin/gx/GXCull.cpp
        ${AURORA_ROOT}/lib/dolphin/gx/GXCpu2Efb.cpp
        ${AURORA_ROOT}/lib/dolphin/gx/GXDispList.cpp
        ${AURORA_ROOT}/lib/dolphin/gx/GXDraw.cpp
        ${AURORA_ROOT}/lib/dolphin/gx/GXExtra.cpp
        ${AURORA_ROOT}/lib/dolphin/gx/GXFifo.cpp
        ${AURORA_ROOT}/lib/dolphin/gx/GXFrameBuffer.cpp
        ${AURORA_ROOT}/lib/dolphin/gx/GXGeometry.cpp
        ${AURORA_ROOT}/lib/dolphin/gx/GXGet.cpp
        ${AURORA_ROOT}/lib/dolphin/gx/GXLighting.cpp
        ${AURORA_ROOT}/lib/dolphin/gx/GXManage.cpp
        ${AURORA_ROOT}/lib/dolphin/gx/GXAurora.cpp
        ${AURORA_ROOT}/lib/dolphin/gx/GXPerf.cpp
        ${AURORA_ROOT}/lib/dolphin/gx/GXPixel.cpp
        ${AURORA_ROOT}/lib/dolphin/gx/GXTev.cpp
        ${AURORA_ROOT}/lib/dolphin/gx/GXTexture.cpp
        ${AURORA_ROOT}/lib/dolphin/gx/GXTransform.cpp
        ${AURORA_ROOT}/lib/dolphin/gx/GXVert.cpp
        ${AURORA_ROOT}/lib/gx/fifo.cpp
        ${AURORA_ROOT}/lib/gx/command_processor.cpp
        ${AURORA_ROOT}/lib/gx/regs.cpp
        ${AURORA_ROOT}/lib/gx/attr_fmt.cpp
        ${AURORA_ROOT}/lib/gx/dl.cpp
        # gd
        ${AURORA_ROOT}/lib/dolphin/gd/GDBase.cpp
        ${AURORA_ROOT}/lib/dolphin/gd/GDGeometry.cpp
        ${AURORA_ROOT}/lib/dolphin/gd/GDIndirect.cpp
        ${AURORA_ROOT}/lib/dolphin/gd/GDLight.cpp
        ${AURORA_ROOT}/lib/dolphin/gd/GDPixel.cpp
        ${AURORA_ROOT}/lib/dolphin/gd/GDTev.cpp
        ${AURORA_ROOT}/lib/dolphin/gd/GDTexture.cpp
        ${AURORA_ROOT}/lib/dolphin/gd/GDTransform.cpp
        ${AURORA_ROOT}/lib/dolphin/gd/GDAurora.cpp
        # GX texture formats to RGBA8 (CPU, no GPU code); texture uploads go through it
        ${AURORA_ROOT}/lib/gfx/texture_convert.cpp
        # the gfx contract without a GPU (milestone 2 replaces it with the RSX backend)
        ${TP3_PLATFORM}/gfx_null/gfx_null.cpp)
target_include_directories(tp3_aurora PRIVATE
        "${AURORA_ROOT}/lib"
        "${AURORA_ROOT}/lib/dolphin/gx"
        "${TP3_PLATFORM}"
        "${TP3_DEPS_DIR}/rmlui/Include"
        "${TP3_DEPS_DIR}/imgui")
target_compile_definitions(tp3_aurora PUBLIC AURORA TARGET_PC AURORA_ENABLE_GX AURORA_ENABLE_RMLUI)
target_link_libraries(tp3_aurora PUBLIC tp3_platform_headers tp3_nod tp3_runtime PRIVATE tp3_aurora_mtx)

# --- melee-ps3's GP decoder and RSX backend (milestone 2; docs/M2_PLAN.md) ---
set(TP3_MELEE_GX "${TP3_PLATFORM}/gx_rsx/melee/gx")
add_library(tp3_gx_rsx STATIC
        ${TP3_MELEE_GX}/gp.c
        ${TP3_MELEE_GX}/fifo.c
        ${TP3_MELEE_GX}/backend.c
        ${TP3_MELEE_GX}/tevgen.c
        ${TP3_MELEE_GX}/fpgen.c
        ${TP3_MELEE_GX}/xfgen.c
        ${TP3_MELEE_GX}/vpgen.c
        ${TP3_MELEE_GX}/vtx.c
        ${TP3_MELEE_GX}/texdec.c
        ${TP3_MELEE_GX}/rsxdev_cell.c
        ${TP3_MELEE_GX}/vxjob.c
        ${TP3_MELEE_GX}/vxjob_cell.c
        ${TP3_PLATFORM}/gx_rsx/melee_os_shim.c
        ${TP3_PLATFORM}/gx_rsx/gx_glue.c)
target_include_directories(tp3_gx_rsx PRIVATE
        "${TP3_PLATFORM}/gx_rsx/melee/include"
        "${TP3_PLATFORM}/gx_rsx"
        "${TP3_PLATFORM}/gx_rsx/melee_sdk")
# The GP's "physical" addresses are DuskOnPS3's compact region map, not Aurora's MEM1 offsets.
target_compile_definitions(tp3_gx_rsx PRIVATE TARGET_PS3=1
        PS3_DUMP_FRAMES=150 # M2 debugging: raw XFB dumps /dev_hdd0/tmp/duskonps3_xfb_150|300_640x480.raw
        OSPhysicalToCached=tp3_gp_phys_to_ptr OSCachedToPhysical=tp3_gp_ptr_to_phys)
# melee-ps3 is built with GCC 7.2; GCC 14+ made these warnings errors.
target_compile_options(tp3_gx_rsx PRIVATE -std=gnu11 -Wno-deprecated-declarations -include stdio.h
        -Wno-error=incompatible-pointer-types -Wno-error=implicit-function-declaration -Wno-error=int-conversion)
target_link_libraries(tp3_gx_rsx PUBLIC rsx gcm_sys sysutil lv2)

# Milestone 2 switch: ON draws through melee-ps3's RSX backend (Aurora's FIFO processor replaced);
# OFF keeps milestone 1's null renderer and pulsing screen.
option(TP3_GX_RSX "Draw through melee-ps3's GP decoder and RSX backend" ON)
if (TP3_GX_RSX)
    get_target_property(_tp3_aurora_srcs tp3_aurora SOURCES)
    list(REMOVE_ITEM _tp3_aurora_srcs "${AURORA_ROOT}/lib/gx/command_processor.cpp")
    set_property(TARGET tp3_aurora PROPERTY SOURCES ${_tp3_aurora_srcs})
    target_compile_definitions(tp3_runtime PRIVATE TP3_GX_RSX=1)
    target_compile_definitions(tp3_aurora PRIVATE TP3_GX_RSX=1)
endif ()
