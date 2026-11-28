#pragma once
// A low-priority thread that writes to the run log every 2 s (every 15 s after the first minute)
// what the game thread last reported: its phase and frame count. If the log keeps getting these
// lines after the game stops moving, the game hung; if the lines stop, the process died.
namespace tp3 {
void watchdog_start() noexcept;
void set_phase(const char* phase) noexcept; // a string literal
void frame_done() noexcept;
} // namespace tp3
