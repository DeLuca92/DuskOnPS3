// DuskOnPS3 hardware check: the first program to run on a real console.
// Checks the C++20 runtime the game needs (threads, mutexes, exceptions, big heap blocks),
// writes a report to /dev_hdd0/tmp/duskonps3_hello.txt (and to a USB stick if one is plugged in)
// and shows the summary in a system dialog. Press X to close it and return to the XMB.
#include <atomic>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <unistd.h>

#include <sys/memory.h>
#include <sys/heap_config.h>
#include <sys/process.h>
#include <sys/systime.h>

#include "runtime/log.hpp"
#include "runtime/screen.hpp"

SYS_PROCESS_PARAM(1001, 0x100000);
// The newlib malloc arena: PS3DK maps 64 MiB by default, whose largest free block (56 MiB on a
// real console) cannot hold Aurora's 64 MiB MEM1. The process has 213 MiB of user memory; 180 MiB
// for malloc leaves room for thread stacks, system utilities and SPU images.
PS3TC_HEAP_SIZE(UINT64_C(180) * 1024 * 1024);

namespace {

std::string g_report;

void line(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void line(const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    g_report += buf;
    g_report += '\n';
    std::printf("%s\n", buf);
}

bool check_threads() {
    std::mutex m;
    long total = 0;
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; t++) {
        threads.emplace_back([&, t] {
            for (int i = 0; i < 10000; i++) {
                std::lock_guard lock(m);
                total += t + 1;
            }
        });
    }
    for (auto& th : threads) th.join();
    return total == 10000L * (1 + 2 + 3 + 4);
}

bool check_exceptions() {
    try {
        throw std::runtime_error("ok");
    } catch (const std::exception& e) {
        return std::strcmp(e.what(), "ok") == 0;
    }
    return false;
}

// Largest single block malloc gives, in MiB steps (the game wants big arenas).
unsigned largest_block_mib() {
    unsigned best = 0;
    for (unsigned mib = 8; mib <= 256; mib += 8) {
        void* p = std::malloc(size_t(mib) << 20);
        if (!p) break;
        std::memset(p, 0xA5, 4096);
        std::free(p);
        best = mib;
    }
    return best;
}

void write_report(const char* path) {
    if (FILE* f = std::fopen(path, "w")) {
        std::fwrite(g_report.data(), 1, g_report.size(), f);
        std::fclose(f);
        line("report written: %s", path);
    }
}

}  // namespace

int main() {
    line("DuskOnPS3 hardware check");
    line("pointer size: %u bytes, %s-endian", unsigned(sizeof(void*)),
         std::endian::native == std::endian::big ? "big" : "little");

    sys_memory_info_t mem{};
    if (sys_memory_get_user_memory_size(&mem) == 0) {
        line("user memory: %u MiB total, %u MiB available", unsigned(mem.total_user_memory >> 20),
             unsigned(mem.available_user_memory >> 20));
    }
    line("largest malloc block: %u MiB", largest_block_mib());
    line("hardware threads: %u", std::thread::hardware_concurrency());

    const bool threads_ok = check_threads();
    const bool exceptions_ok = check_exceptions();
    line("std::thread + std::mutex: %s", threads_ok ? "OK" : "FAIL");
    line("C++ exceptions: %s", exceptions_ok ? "OK" : "FAIL");
    line("timebase frequency: %llu Hz", (unsigned long long)sysGetTimebaseFrequency());

    // A real console shows system dialogs only while the program keeps flipping frames.
    tp3::screen::init();
    line("screen: %ux%u", tp3::screen::width(), tp3::screen::height());
    write_report("/dev_hdd0/tmp/duskonps3_hello.txt");
    write_report("/dev_usb000/duskonps3_hello.txt");
    std::string msg = g_report + "\nPress X to close.";
    tp3::screen::message(msg.c_str());
    return 0;
}
