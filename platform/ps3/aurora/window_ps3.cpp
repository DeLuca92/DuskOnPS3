// aurora::window (lib/window.hpp, pinned 3227d76c) on the PS3, without SDL.
//
// Upstream's lib/window.cpp is an SDL3 window, its event pump and its surface bookkeeping. The PS3
// has one full-screen display set up by runtime/screen.cpp, no window manager and no SDL, so this
// keeps the contract and reports that fixed display: the GX framebuffer is the GameCube's 640x480
// (what the null renderer keeps), the native size is the TV mode. Events: only AURORA_EXIT, when the
// user quits from the PS button menu, and pads that came and went (compat/pad_ps3.cpp reads cellPad
// and answers SDL's gamepad API for Aurora's input code).
#include "window.hpp"

#include "input.hpp"
#include "compat/pad_ps3.hpp"

#include "runtime/log.hpp"
#include "runtime/screen.hpp"

namespace aurora::window {
namespace {
bool g_presentable = true;
AuroraEvent g_events[16];
float g_fbScale = 1.f;
} // namespace

SurfaceLock::SurfaceLock() noexcept = default;
SurfaceLock::~SurfaceLock() = default;

bool initialize() { return tp3::screen::init(); }
bool initialize_event_watch() { return true; }
bool push_custom_event(CustomEvent) { return true; }
void shutdown() {}
bool create_window(AuroraBackend) { return tp3::screen::ready(); }
bool create_renderer() { return true; }
void destroy_window() {}
void show_window() {}

AuroraWindowSize get_window_size() {
    const uint32_t nw = tp3::screen::width() ? tp3::screen::width() : 1280;
    const uint32_t nh = tp3::screen::height() ? tp3::screen::height() : 720;
    return AuroraWindowSize{
        .width = nw,
        .height = nh,
        .fb_width = 640,
        .fb_height = 480,
        .native_fb_width = nw,
        .native_fb_height = nh,
        .scale = g_fbScale,
    };
}

const AuroraEvent* poll_events() {
    int n = 0;
    if (tp3::screen::exit_requested()) {
        g_events[n++].type = AURORA_EXIT;
    }
    Tp3PadChange changes[7];
    const int nc = tp3_pad_poll(changes, 7);
    for (int i = 0; i < nc && n < 15; i++) {
        if (changes[i].added) {
            const auto instance = aurora::input::add_controller(changes[i].id);
            if (instance < 0) continue;
            g_events[n] = AuroraEvent{};
            g_events[n].type = AURORA_CONTROLLER_ADDED;
            g_events[n++].controller = instance;
        } else {
            aurora::input::remove_controller(changes[i].id);
            g_events[n] = AuroraEvent{};
            g_events[n].type = AURORA_CONTROLLER_REMOVED;
            g_events[n++].controller = changes[i].id;
        }
    }
    g_events[n].type = AURORA_NONE;
    return g_events;
}

SDL_Window* get_sdl_window() { return nullptr; }
SDL_Renderer* get_sdl_renderer() { return nullptr; }
bool is_paused() noexcept { return false; }
bool is_presentable() noexcept { return g_presentable; }
void set_surface_ready(bool ready) noexcept { g_presentable = ready; }
void set_title(const char*) {}
void set_fullscreen(bool) {}
bool get_fullscreen() { return true; }
void set_window_size(uint32_t, uint32_t) {}
void set_window_position(uint32_t, uint32_t) {}
void center_window() {}
void request_frame_buffer_resize() {}
void set_frame_buffer_scale(float scale) { g_fbScale = scale > 0.f ? scale : 1.f; }
void set_frame_buffer_aspect_fit(bool) {}
void set_background_input(bool) {}
} // namespace aurora::window
