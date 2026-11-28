#pragma once
// The minimum a PS3 program needs on screen: the RSX set up with two display buffers at the TV's
// resolution, a clear colour flipped at vsync, and system dialogs, which on a real console only show
// while the program keeps flipping frames. Until the RSX renderer exists (milestone 2) this is what
// the null graphics backend presents each frame.
#include <cstdint>

namespace tp3::screen {
bool init() noexcept;
bool ready() noexcept;
uint32_t width() noexcept;
uint32_t height() noexcept;
// Clears the back buffer to 0xRRGGBB and flips it at the next vsync. Also runs the system callbacks.
void clear_and_flip(uint32_t rgb) noexcept;
// The game's frame (the EFB through the RSX backend); with the null renderer, a plain colour.
void present_game_frame() noexcept;
// Shows a system dialog over the screen and keeps flipping until it closes (X pressed) or, when
// seconds > 0, until that time passes. Returns false if the dialog could not be opened.
bool message(const char* text, int seconds = 0) noexcept;
// Runs the system callbacks (PS button menu, quit); any thread.
void poll_system() noexcept;
// Leaves the RSX idle (before an exit that skips atexit handlers).
void shutdown() noexcept;
// True once the user asked to quit from the PS button menu.
bool exit_requested() noexcept;
} // namespace tp3::screen

extern "C" void tp3_fatal_screen(const char* title, const char* detail);
