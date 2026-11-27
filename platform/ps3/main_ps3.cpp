// DuskOnPS3 entry point: opens the run log and the display, finds the game disc image, then hands
// over to Dusklight's game_main (src/m_Do/m_Do_main.cpp) with that image, as the desktop build
// is started from a command line.
//
// Disc search (disc/disc_locate.cpp): game.iso or any .iso/.gcm/.ciso/.gcz in
//   /dev_hdd0/game/DUSK00001/USRDIR, /dev_hdd0/DuskOnPS3, DuskOnPS3/ on a USB stick, a USB stick's root.
// The first Twilight Princess GameCube disc found (GZ2E01, GZ2P01, GZ2J01) is used, read in place.
#include "disc/disc_report.h"
#include "runtime/log.hpp"
#include "runtime/screen.hpp"

#include <cstdio>
#include <string>

#include <sys/memory.h>
#include <sys/heap_config.h>
#include <sys/process.h>
#include <sys/stat.h>

// The primary thread runs the whole game loop (as on the GameCube): give it the 1 MiB maximum.
SYS_PROCESS_PARAM(1001, 0x100000);
// The newlib malloc arena: PS3DK maps 64 MiB by default, whose largest free block (56 MiB on a
// real console) cannot hold Aurora's 64 MiB MEM1. The process has 213 MiB of user memory; 180 MiB
// for malloc leaves room for thread stacks, system utilities and SPU images.
PS3TC_HEAP_SIZE(UINT64_C(180) * 1024 * 1024);

int game_main(int argc, char* argv[]); // Dusklight

namespace {
constexpr const char* AppDir = "/dev_hdd0/game/DUSK00001/USRDIR";
}

int main(int, char**) {
    tp3::log_init();
    tp3::log_line("DuskOnPS3 starting (milestone 1: game code with null graphics)");
    sys_memory_info_t mem{};
    if (sys_memory_get_user_memory_size(&mem) == 0) {
        tp3::log_line("user memory: %u KiB total, %u KiB available", unsigned(mem.total_user_memory >> 10),
                      unsigned(mem.available_user_memory >> 10));
    }
    if (!tp3::screen::init()) {
        tp3::log_line("display init failed");
    }
    tp3::screen::clear_and_flip(0x302040);
    mkdir(AppDir, 0777);

    TwvDiscReport disc{};
    const int status = twv_disc_find(nullptr, &disc);
    tp3::log_line("disc search: %s (%s)", twv_disc_status_name(status), disc.searched);
    if (status != TWV_DISC_OK) {
        std::string detail = std::string("No usable Twilight Princess GameCube disc image (") +
                             twv_disc_status_name(status) + ").\n" + disc.detail +
                             "\nPut game.iso in a DuskOnPS3 folder on a USB stick, or in " + AppDir + ".";
        tp3::log_copy_to_usb();
        tp3_fatal_screen("DuskOnPS3 could not start:", detail.c_str());
        return 1;
    }
    tp3::log_line("disc: %s %s rev %d (%s, %llu bytes)", disc.path, disc.game_id, disc.revision, disc.format,
                  disc.disc_bytes);

    static char arg0[] = "duskonps3";
    static char arg1[] = "--user-dir";
    static char arg2[] = "/dev_hdd0/game/DUSK00001/USRDIR";
    static char arg3[] = "--dvd";
    static char arg4[TWV_DISC_PATH_BYTES];
    std::snprintf(arg4, sizeof arg4, "%s", disc.path);
    char* args[] = {arg0, arg1, arg2, arg3, arg4, nullptr};

    tp3::log_line("entering game_main");
    const int result = game_main(5, args);
    tp3::log_line("game_main returned %d", result);
    tp3::log_copy_to_usb();
    return result;
}
