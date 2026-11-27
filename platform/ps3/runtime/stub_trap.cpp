// Target of every generated link stub (tools/gen_stubs.py). A stub is a symbol the PS3 build does
// not implement yet; reaching one stops the game with its name in the log, never a silent no-op.
// Same rule as DuskOnVita's runtime/stub_trap.cpp (MIT).
#include "runtime/log.hpp"

#include <cstdlib>

namespace borealis::log {
[[gnu::weak]] void flush();
}

extern "C" void tp3_fatal_screen(const char* title, const char* detail);

extern "C" [[noreturn]] void tp3_stub_trap(const char* symbol) {
    tp3::log_init(); // a stub can fire from a global constructor, before main()
    tp3::log_line("STUB TRAP: unimplemented symbol reached: %s", symbol);
    if (&borealis::log::flush != nullptr) borealis::log::flush();
    tp3::log_flush();
    tp3::log_copy_to_usb();
    tp3_fatal_screen("DuskOnPS3 stopped at a missing piece (stub):", symbol);
    std::_Exit(1);
}
