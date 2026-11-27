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
#include <sys/process.h>
#include <sys/systime.h>

#include <cell/msg_dialog.h>
#include <cell/sysutil.h>

SYS_PROCESS_PARAM(1001, 0x100000);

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

std::atomic<bool> g_dialog_done{false};
void on_button(int, void*) { g_dialog_done = true; }
void on_sysutil(uint64_t status, uint64_t, void*) {
    if (status == CELL_SYSUTIL_REQUEST_EXITGAME) g_dialog_done = true;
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

    write_report("/dev_hdd0/tmp/duskonps3_hello.txt");
    write_report("/dev_usb000/duskonps3_hello.txt");

    cellSysutilRegisterCallback(0, on_sysutil, nullptr);
    std::string msg = g_report + "\nPress X to close.";
    if (cellMsgDialogOpen2(CELL_MSGDIALOG_TYPE_SE_TYPE_NORMAL | CELL_MSGDIALOG_TYPE_BG_VISIBLE |
                               CELL_MSGDIALOG_TYPE_BUTTON_TYPE_OK,
                           msg.c_str(), on_button, nullptr, nullptr) == 0) {
        while (!g_dialog_done) {
            cellSysutilCheckCallback();
            usleep(50 * 1000);
        }
    }
    cellSysutilUnregisterCallback(0);
    return 0;
}
