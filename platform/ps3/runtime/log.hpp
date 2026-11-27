#pragma once
// DuskOnPS3 run log: every line the game, Aurora and Borealis print (stdout and stderr are
// redirected here) plus our own phase markers, in /dev_hdd0/tmp/duskonps3.log. The file is
// line-buffered and flushed at each marker, so after a crash it ends at the last phase reached.
// A copy goes to /dev_usb000/duskonps3.log at exit or at a stub trap when a USB stick is plugged in.
namespace tp3 {
void log_init() noexcept;
void log_line(const char* fmt, ...) noexcept __attribute__((format(printf, 1, 2)));
void log_flush() noexcept;
// Copies the log to the first USB stick found (best effort).
void log_copy_to_usb() noexcept;
} // namespace tp3
