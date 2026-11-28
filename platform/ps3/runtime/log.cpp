#include "runtime/log.hpp"

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include <ctime>
#include <unistd.h>

#include <sysutil/sysutil.h>

#include <sys/systime.h>

namespace tp3 {
namespace {
constexpr const char* LogPath = "/dev_hdd0/tmp/duskonps3.log";
constexpr const char* UsbPaths[] = {"/dev_usb000/duskonps3.log", "/dev_usb001/duskonps3.log",
                                    "/dev_usb006/duskonps3.log"};
bool g_ready = false;
unsigned long long g_start = 0;
int g_tzMinutes = 0; // the console's time zone (system settings), applied to the RTC's UTC time

// Wall-clock time of day in the console's time zone, "HH:MM:SS".
void wall_clock(char (&out)[12]) noexcept {
    const std::time_t now = std::time(nullptr) + std::time_t(g_tzMinutes) * 60;
    std::tm tm{};
    gmtime_r(&now, &tm);
    std::snprintf(out, sizeof out, "%02d:%02d:%02d", tm.tm_hour, tm.tm_min, tm.tm_sec);
}

unsigned long long now_ms() noexcept {
    const unsigned long long freq = sysGetTimebaseFrequency();
    unsigned long long tb;
    asm volatile("mftb %0" : "=r"(tb));
    return freq ? tb / (freq / 1000) : 0;
}
} // namespace

void log_init() noexcept {
    if (g_ready) return;
    // stdout carries Borealis' and Aurora's log lines; stderr joins it.
    if (std::freopen(LogPath, "w", stdout)) {
        std::setvbuf(stdout, nullptr, _IOLBF, 0);
        std::freopen(LogPath, "a", stderr);
        std::setvbuf(stderr, nullptr, _IONBF, 0);
        g_ready = true;
    }
    g_start = now_ms();
    int tz = 0;
    if (sysUtilGetSystemParamInt(SYSUTIL_SYSTEMPARAM_ID_TIMEZONE, &tz) == 0) g_tzMinutes = tz;
    char date[32] = "?";
    const std::time_t now = std::time(nullptr) + std::time_t(g_tzMinutes) * 60;
    std::tm tm{};
    gmtime_r(&now, &tm);
    std::strftime(date, sizeof date, "%Y-%m-%d %H:%M:%S", &tm);
    std::printf("=== run started %s (console time, UTC%+d:%02d) ===\n", date, g_tzMinutes / 60,
                (g_tzMinutes < 0 ? -g_tzMinutes : g_tzMinutes) % 60);
}

void log_line(const char* fmt, ...) noexcept {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    char clock[12];
    wall_clock(clock);
    std::printf("[%s %7llu ms] [duskonps3] %s\n", clock, now_ms() - g_start, buf);
    std::fflush(stdout);
}

void log_flush() noexcept { std::fflush(stdout); }

void log_copy_to_usb() noexcept {
    std::fflush(stdout);
    FILE* in = std::fopen(LogPath, "rb");
    if (!in) return;
    for (const char* path : UsbPaths) {
        if (FILE* out = std::fopen(path, "wb")) {
            char buf[16384];
            std::size_t n;
            std::rewind(in);
            while ((n = std::fread(buf, 1, sizeof buf, in)) > 0) std::fwrite(buf, 1, n, out);
            std::fclose(out);
            break;
        }
    }
    std::fclose(in);
}
} // namespace tp3

// C entry point for compat/newlib_gaps.c.
extern "C" void tp3_log_c(const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    tp3::log_line("%s", buf);
}
