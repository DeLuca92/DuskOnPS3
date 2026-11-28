// Graphics switches on the pad, for finding which pass draws wrong on the console (milestone 2):
// hold SELECT and press
//   L1  bloom: Dusk -> Classic -> Off
//   R1  depth of field: Dusk -> Classic -> Off
//   L2  fog on / off (the GX backend draws without it)
//   R2  indirect texturing on / off (the GX backend draws without it)
//   △   draws into offscreen frame buffers (shadows, blur) on / off
//   □   TEV compare stages on / off
//   START  save this frame: /dev_hdd0/tmp/duskonps3_shot_<frame>_<w>x<h>.raw
// Each change goes to the run log. Called by compat/pad_ps3.cpp.
#include <dolphin/os.h>

#include "dusk/settings.h"
#include "runtime/log.hpp"

extern "C" void tp3_gx_set_debug(unsigned flags);

namespace {
unsigned g_gxDebug = 0;

template <typename E>
E next_mode(E v) {
    // Dusk (2) -> Classic (1) -> Off (0) -> Dusk
    return static_cast<E>(static_cast<int>(v) == 0 ? 2 : static_cast<int>(v) - 1);
}
const char* mode_name(int v) { return v == 0 ? "off" : v == 1 ? "Classic" : "Dusk"; }
} // namespace

extern "C" void tp3_debug_key(int key) {
    auto& game = dusk::getSettings().game;
    switch (key) {
    case 0: {
        const auto v = next_mode(game.bloomMode.getValue());
        game.bloomMode.setValue(v);
        tp3::log_line("debug keys: bloom %s", mode_name(int(v)));
        break;
    }
    case 1: {
        const auto v = next_mode(game.depthOfFieldMode.getValue());
        game.depthOfFieldMode.setValue(v);
        tp3::log_line("debug keys: depth of field %s", mode_name(int(v)));
        break;
    }
    case 2:
        g_gxDebug ^= 1;
        tp3_gx_set_debug(g_gxDebug);
        tp3::log_line("debug keys: fog %s", (g_gxDebug & 1) ? "off" : "on");
        break;
    case 3:
        g_gxDebug ^= 2;
        tp3_gx_set_debug(g_gxDebug);
        tp3::log_line("debug keys: indirect texturing %s", (g_gxDebug & 2) ? "off" : "on");
        break;
    case 4:
        g_gxDebug ^= 4;
        tp3_gx_set_debug(g_gxDebug);
        tp3::log_line("debug keys: offscreen draws %s", (g_gxDebug & 4) ? "off" : "on");
        break;
    case 5:
        g_gxDebug ^= 8;
        tp3_gx_set_debug(g_gxDebug);
        tp3::log_line("debug keys: TEV compare %s", (g_gxDebug & 8) ? "off" : "on");
        break;
    case 6:
        tp3_gx_set_debug(g_gxDebug | 0x10000);
        tp3::log_line("debug keys: frame saved (duskonps3_shot_*.raw)");
        break;
    default:
        break;
    }
}
