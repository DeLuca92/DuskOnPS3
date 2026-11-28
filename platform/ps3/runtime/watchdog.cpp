#include "runtime/watchdog.hpp"
#include "runtime/log.hpp"
#include "runtime/screen.hpp"

#include <cstdlib>

extern "C" void tp3_gx_diag(char* buf, unsigned size) __attribute__((weak));

#include <atomic>
#include <pthread.h>
#include <unistd.h>

namespace tp3 {
namespace {
std::atomic<const char*> g_phase{"start"};
std::atomic<unsigned> g_frames{0};

void* watchdog_main(void*) {
    unsigned ticks = 0, lastFrames = ~0u, sinceLog = 0;
    unsigned exitTicks = 0, exitFrames = 0;
    unsigned stuckTicks = 0, stuckFrames = ~0u;
    for (;;) {
        usleep(500 * 1000);
        // A stuck game also stops the PS button menu (the system draws it over the game's frames), so
        // nobody can ask to quit: after 15 s without a new frame, the watchdog quits by itself.
        {
            const unsigned f = g_frames.load();
            if (f != stuckFrames || f == 0) {
                stuckFrames = f;
                stuckTicks = 0;
            } else if (++stuckTicks == 30) {
                char diag[384] = "";
                if (tp3_gx_diag) tp3_gx_diag(diag, sizeof diag);
                log_line("watchdog: no new frame for 15 s (phase=%s, frames=%u); back to the XMB. %s",
                         g_phase.load(), f, diag);
                log_copy_to_usb();
                screen::shutdown();
                std::_Exit(0);
            }
        }
        // The PS button's "Quit game" reaches the program through the system callbacks, which the
        // game loop runs each frame. When the game is stuck nobody runs them: this thread does too.
        screen::poll_system();
        if (screen::exit_requested()) {
            if (exitTicks == 0) exitFrames = g_frames.load();
            // The game loop exits by itself within a frame or two; after 3 s it is stuck.
            if (++exitTicks >= 6 && g_frames.load() == exitFrames) {
                log_line("watchdog: quit requested and the game is stuck (phase=%s, frames=%u); "
                         "stopping it", g_phase.load(), exitFrames);
                log_copy_to_usb();
                screen::shutdown();
                std::_Exit(0);
            }
        }
        if (++sinceLog < (ticks < 30 ? 4u : 30u)) continue;
        sinceLog = 0;
        ++ticks;
        const unsigned frames = g_frames.load();
        log_line("watchdog: phase=%s frames=%u%s", g_phase.load(), frames,
                 frames == lastFrames ? " (no new frame since last check)" : "");
        if (frames == lastFrames && tp3_gx_diag) {
            char diag[384];
            tp3_gx_diag(diag, sizeof diag);
            log_line("watchdog: %s", diag);
        }
        lastFrames = frames;
    }
    return nullptr;
}
} // namespace

void watchdog_start() noexcept {
    pthread_t t;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 64 * 1024);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_create(&t, &attr, watchdog_main, nullptr);
    pthread_attr_destroy(&attr);
}

void set_phase(const char* phase) noexcept { g_phase.store(phase); }
void frame_done() noexcept { g_frames.fetch_add(1); }
} // namespace tp3
