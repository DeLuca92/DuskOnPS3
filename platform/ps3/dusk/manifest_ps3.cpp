// dusk::mods::manifest (src/dusk/mods/manifest.hpp) on the PS3: no symbol manifest.
//
// Upstream's manifest.cpp maps a zstd-compressed symbol table shipped next to the desktop binary
// and checks it against the image's build id, so mods can hook functions by name. The PS3 build
// ships no manifest and links no zstd, and native mods cannot load on the PS3 (patches/dusklight/
// 0005). This is upstream's own "missing manifest" behaviour: initialize() leaves by-name resolution
// unavailable, hooks by address are unaffected, and nothing about the game changes.
#include "dusk/mods/manifest.hpp"

#include "runtime/log.hpp"

namespace dusk::mods::manifest {

void initialize() {
    static bool logged = false;
    if (!logged) {
        logged = true;
        tp3::log_line("mods: no symbol manifest on the PS3 (by-name hooks unavailable)");
    }
}

bool available() { return false; }

const std::vector<uint8_t>& image_build_id() {
    static const std::vector<uint8_t> none;
    return none;
}

ResolveStatus resolve(const char*, void** outAddr, HookSymbolFlags*) {
    if (outAddr) *outAddr = nullptr;
    return ResolveStatus::Unavailable;
}

bool has_inline_sites(const void*, const char** outName) {
    if (outName) *outName = nullptr;
    return false;
}

}  // namespace dusk::mods::manifest
