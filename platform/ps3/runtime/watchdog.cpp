#include "runtime/watchdog.hpp"
#include "runtime/log.hpp"

#include <atomic>
#include <pthread.h>
#include <unistd.h>

namespace tp3 {
namespace {
std::atomic<const char*> g_phase{"start"};
std::atomic<unsigned> g_frames{0};

void* watchdog_main(void*) {
    unsigned ticks = 0, lastFrames = ~0u;
    for (;;) {
        const unsigned seconds = ticks < 30 ? 2 : 15;
        sleep(seconds);
        ++ticks;
        const unsigned frames = g_frames.load();
        log_line("watchdog: phase=%s frames=%u%s", g_phase.load(), frames,
                 frames == lastFrames ? " (no new frame since last check)" : "");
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
