// RSX set-up and flip after PSL1GHT's samples/sys/msgdialog rsxutil.cpp (MIT, PSL1GHT Development Team).
#include "runtime/screen.hpp"
#include "runtime/log.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <malloc.h>
#include <string>
#include <unistd.h>

#include <rsx/rsx.h>
#include <sysutil/msg.h>
#include <sysutil/sysutil.h>
#include <sysutil/video.h>

namespace tp3::screen {
#if TP3_GX_RSX
// Milestone 2: melee-ps3's RSX device owns the display (lv2 allows one rsxInit), so the screen is a
// display copy of the EFB presented through it (gx_rsx/gx_glue.c). System dialogs still need frames
// to keep coming, which presenting provides.
} // namespace tp3::screen

extern "C" {
int tp3_gx_init(void);
void tp3_gx_set_clear_color(uint32_t rgb);
void tp3_gx_present(uint32_t efb_w, uint32_t efb_h);
void tp3_gx_stop(void);
void tp3_gx_set_overlay(int on);
}

namespace tp3::screen {
namespace {
bool g_ready = false;
uint32_t g_width = 0, g_height = 0;
volatile bool g_exit = false;
volatile int g_dialogResult = 0;

void on_sysutil(u64 status, u64, void*) {
    if (status == SYSUTIL_EXIT_GAME) g_exit = true;
    else if (status == SYSUTIL_DRAW_BEGIN) tp3_gx_set_overlay(1);
    else if (status == SYSUTIL_DRAW_END) tp3_gx_set_overlay(0);
}
void on_dialog(msgButton button, void*) {
    g_dialogResult = button == MSG_DIALOG_BTN_OK ? 1 : (button == MSG_DIALOG_BTN_NONE ? -1 : 2);
}
void at_exit() { tp3_gx_stop(); }
} // namespace

bool init() noexcept {
    if (g_ready) return true;
    if (!tp3_gx_init()) {
        tp3::log_line("screen: the RSX backend did not start");
        return false;
    }
    videoState state;
    videoResolution res;
    if (videoGetState(0, 0, &state) == 0 && videoGetResolution(state.displayMode.resolution, &res) == 0) {
        g_width = res.width;
        g_height = res.height;
    }
    sysUtilRegisterCallback(SYSUTIL_EVENT_SLOT0, on_sysutil, nullptr);
    std::atexit(at_exit);
    g_ready = true;
    tp3::log_line("screen: %ux%u through melee-ps3's RSX backend", g_width, g_height);
    return true;
}

bool ready() noexcept { return g_ready; }
uint32_t width() noexcept { return g_width; }
uint32_t height() noexcept { return g_height; }
bool exit_requested() noexcept { return g_exit; }
void poll_system() noexcept { sysUtilCheckCallback(); }
void shutdown() noexcept { tp3_gx_stop(); }

void present_game_frame() noexcept {
    sysUtilCheckCallback();
    tp3_gx_present(640, 480);
}

void clear_and_flip(uint32_t rgb) noexcept {
    sysUtilCheckCallback();
    if (!g_ready) return;
    tp3_gx_set_clear_color(rgb);
    tp3_gx_present(640, 480);
}

bool message(const char* text, int seconds) noexcept {
    if (!g_ready && !init()) return false;
    g_dialogResult = 0;
    const msgType type = msgType(MSG_DIALOG_NORMAL | (seconds > 0 ? 0 : MSG_DIALOG_BTN_TYPE_OK) |
                                 MSG_DIALOG_DISABLE_CANCEL_ON);
    if (msgDialogOpen2(type, text, on_dialog, nullptr, nullptr) != 0) return false;
    if (seconds > 0) msgDialogClose(float(seconds) * 1000.f);
    while (g_dialogResult == 0 && !g_exit) clear_and_flip(0x101018);
    msgDialogAbort();
    for (int i = 0; i < 10; i++) clear_and_flip(0x101018);
    return true;
}
} // namespace tp3::screen
#else

namespace {
constexpr uint32_t CommandBufferSize = 0x100000;
// Main-memory area the RSX maps (command buffer and anything it reads from main memory). The null
// renderer only clears and flips, so 8 MiB; the RSX renderer (milestone 2) sizes it again.
constexpr uint32_t HostSize = 8 * 1024 * 1024;
constexpr uint32_t LabelIndex = 255;

gcmContextData* g_ctx = nullptr;
uint32_t g_width = 0, g_height = 0, g_pitch = 0;
uint32_t g_colorOffset[2];
uint32_t g_depthOffset = 0, g_depthPitch = 0;
uint32_t g_current = 0;
bool g_firstFlip = true;
uint32_t g_label = 1;
volatile bool g_exit = false;
volatile int g_dialogResult = 0;

void wait_idle() {
    rsxSetWriteBackendLabel(g_ctx, LabelIndex, g_label);
    rsxSetWaitLabel(g_ctx, LabelIndex, g_label);
    ++g_label;
    rsxSetWriteBackendLabel(g_ctx, LabelIndex, g_label);
    rsxFlushBuffer(g_ctx);
    while (*(vu32*)gcmGetLabelAddress(LabelIndex) != g_label) usleep(30);
    ++g_label;
}

void set_target(uint32_t index) {
    gcmSurface sf;
    std::memset(&sf, 0, sizeof sf);
    sf.colorFormat = GCM_SURFACE_X8R8G8B8;
    sf.colorTarget = GCM_SURFACE_TARGET_0;
    sf.colorLocation[0] = GCM_LOCATION_RSX;
    sf.colorOffset[0] = g_colorOffset[index];
    sf.colorPitch[0] = g_pitch;
    for (int i = 1; i < 4; i++) {
        sf.colorLocation[i] = GCM_LOCATION_RSX;
        sf.colorPitch[i] = 64;
    }
    sf.depthFormat = GCM_SURFACE_ZETA_Z16;
    sf.depthLocation = GCM_LOCATION_RSX;
    sf.depthOffset = g_depthOffset;
    sf.depthPitch = g_depthPitch;
    sf.type = GCM_SURFACE_TYPE_LINEAR;
    sf.antiAlias = GCM_SURFACE_CENTER_1;
    sf.width = g_width;
    sf.height = g_height;
    rsxSetSurface(g_ctx, &sf);
}

void on_sysutil(u64 status, u64, void*) {
    if (status == SYSUTIL_EXIT_GAME) g_exit = true;
}

// At process exit the RSX must be idle and no flip pending, as PSL1GHT's samples do
// (gcmSetWaitFlip + rsxFinish); leaving with the RSX busy can take the whole console down.
void shutdown_rsx() {
    if (!g_ctx) return;
    gcmSetWaitFlip(g_ctx);
    rsxFinish(g_ctx, 1);
    sysUtilUnregisterCallback(SYSUTIL_EVENT_SLOT0);
}

void on_dialog(msgButton button, void*) {
    g_dialogResult = button == MSG_DIALOG_BTN_OK ? 1 : (button == MSG_DIALOG_BTN_NONE ? -1 : 2);
}
} // namespace

bool init() noexcept {
    if (g_ctx) return true;
    void* host = memalign(1024 * 1024, HostSize);
    if (!host || rsxInit(&g_ctx, CommandBufferSize, HostSize, host) != 0 || !g_ctx) {
        tp3::log_line("screen: rsxInit failed");
        g_ctx = nullptr;
        return false;
    }
    videoState state;
    videoResolution res;
    videoGetState(0, 0, &state);
    videoGetResolution(state.displayMode.resolution, &res);
    videoConfiguration vconfig;
    std::memset(&vconfig, 0, sizeof vconfig);
    vconfig.resolution = state.displayMode.resolution;
    vconfig.format = VIDEO_BUFFER_FORMAT_XRGB;
    vconfig.pitch = res.width * sizeof(uint32_t);
    wait_idle();
    videoConfigure(0, &vconfig, nullptr, 0);
    gcmSetFlipMode(GCM_FLIP_VSYNC);

    g_width = res.width;
    g_height = res.height;
    g_pitch = g_width * sizeof(uint32_t);
    for (int i = 0; i < 2; i++) {
        void* fb = rsxMemalign(64, g_height * g_pitch);
        rsxAddressToOffset(fb, &g_colorOffset[i]);
        gcmSetDisplayBuffer(i, g_colorOffset[i], g_pitch, g_width, g_height);
    }
    g_depthPitch = g_width * sizeof(uint32_t);
    void* depth = rsxMemalign(64, g_height * g_depthPitch * 2);
    rsxAddressToOffset(depth, &g_depthOffset);
    set_target(g_current);
    sysUtilRegisterCallback(SYSUTIL_EVENT_SLOT0, on_sysutil, nullptr);
    std::atexit(shutdown_rsx);
    tp3::log_line("screen: %ux%u", g_width, g_height);
    return true;
}

bool ready() noexcept { return g_ctx != nullptr; }
uint32_t width() noexcept { return g_width; }
uint32_t height() noexcept { return g_height; }
bool exit_requested() noexcept { return g_exit; }

void clear_and_flip(uint32_t rgb) noexcept {
    sysUtilCheckCallback();
    if (!g_ctx) return;
    rsxSetClearColor(g_ctx, rgb);
    rsxSetClearDepthStencil(g_ctx, 0xffffffff);
    rsxClearSurface(g_ctx, GCM_CLEAR_R | GCM_CLEAR_G | GCM_CLEAR_B | GCM_CLEAR_A | GCM_CLEAR_S | GCM_CLEAR_Z);
    if (!g_firstFlip) {
        while (gcmGetFlipStatus() != 0) usleep(200);
    }
    gcmResetFlipStatus();
    gcmSetFlip(g_ctx, g_current);
    rsxFlushBuffer(g_ctx);
    gcmSetWaitFlip(g_ctx);
    g_current ^= 1;
    set_target(g_current);
    g_firstFlip = false;
}

bool message(const char* text, int seconds) noexcept {
    if (!g_ctx && !init()) return false;
    g_dialogResult = 0;
    const msgType type = msgType(MSG_DIALOG_NORMAL | (seconds > 0 ? 0 : MSG_DIALOG_BTN_TYPE_OK) |
                                 MSG_DIALOG_DISABLE_CANCEL_ON);
    if (msgDialogOpen2(type, text, on_dialog, nullptr, nullptr) != 0) return false;
    if (seconds > 0) msgDialogClose(float(seconds) * 1000.f);
    while (g_dialogResult == 0 && !g_exit) clear_and_flip(0x101018);
    msgDialogAbort();
    for (int i = 0; i < 10; i++) clear_and_flip(0x101018); // let the dialog fade out
    return true;
}
void present_game_frame() noexcept { clear_and_flip(0x302040); }
void poll_system() noexcept { sysUtilCheckCallback(); }
void shutdown() noexcept { shutdown_rsx(); }
} // namespace tp3::screen
#endif


extern "C" void tp3_fatal_screen(const char* title, const char* detail) {
    std::string text = std::string(title) + "\n\n" + (detail ? detail : "") +
                       "\n\nThe log is in /dev_hdd0/tmp/duskonps3.log (and on the USB stick).";
    tp3::screen::message(text.c_str());
}
