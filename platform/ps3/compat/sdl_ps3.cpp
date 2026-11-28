// The part of SDL3 that Dusklight, Aurora and Borealis call on the way to and through the game
// loop, implemented on the PS3's own services. There is no SDL port for the PS3 and the build links
// no SDL library: every other SDL symbol stays a named trap stub (link_report.txt), so a call this
// file does not cover shows up in the log instead of silently doing nothing.
//
//   time         timebase (79.8 MHz) for ticks and the performance counter; usleep for delays
//   init/thread  SDL_Init succeeds for the subsystems the platform layer replaces; main-thread checks
//   errors       a per-process last-error string
//   paths        the app folder on the HDD; files and folders through newlib (lv2 fs)
//   IO streams   SDL_IOStream over FILE*
//   audio        the stream callback paced at 48 kHz by a PS3 thread; samples dropped until
//                milestone 3 (cellAudio)
//   input        no keyboard or mouse; no sensors
//   properties   accepted and dropped (window creation properties; there is no window)
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_misc.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_sensor.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_thread.h>
#include <SDL3/SDL_timer.h>

#include <atomic>
#include <vector>
#include <unistd.h>
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>

#include <sys/systime.h>

#include "runtime/log.hpp"

namespace {
constexpr const char* AppDir = "/dev_hdd0/game/DUSK00001/USRDIR/";

uint64_t timebase() noexcept {
    uint64_t tb;
    asm volatile("mftb %0" : "=r"(tb));
    return tb;
}
uint64_t tb_freq() noexcept {
    static const uint64_t f = [] {
        const uint64_t v = sysGetTimebaseFrequency();
        return v ? v : uint64_t(79800000);
    }();
    return f;
}
const uint64_t g_tbStart = timebase();
pthread_t g_mainThread = pthread_self();
thread_local std::string g_error;
}  // namespace

struct SDL_IOStream {
    FILE* file;
    SDL_IOStatus status;
};

extern "C" {

// --- time ---
Uint64 SDL_GetTicks(void) { return SDL_GetTicksNS() / SDL_NS_PER_MS; }
Uint64 SDL_GetTicksNS(void) {
    const uint64_t t = timebase() - g_tbStart, f = tb_freq();
    return (t / f) * SDL_NS_PER_SECOND + (t % f) * SDL_NS_PER_SECOND / f;
}
Uint64 SDL_GetPerformanceCounter(void) { return timebase(); }
Uint64 SDL_GetPerformanceFrequency(void) { return tb_freq(); }
void SDL_DelayPrecise(Uint64 ns) {
    if (ns >= 1000) usleep(useconds_t(ns / 1000));
}

// --- init, threads ---
bool SDL_Init(SDL_InitFlags flags) {
    tp3::log_line("SDL_Init(0x%x): PS3 platform layer (no SDL library)", unsigned(flags));
    return true;
}
void SDL_QuitSubSystem(SDL_InitFlags) {}
bool SDL_SetAppMetadata(const char*, const char*, const char*) { return true; }
bool SDL_IsMainThread(void) { return pthread_equal(pthread_self(), g_mainThread) != 0; }
bool SDL_RunOnMainThread(SDL_MainThreadCallback callback, void* userdata, bool) {
    // The PS3 build has no SDL event loop to queue onto: the callback runs here. Callers on the
    // main thread (the common case) get exactly SDL's behaviour.
    if (callback) callback(userdata);
    return true;
}
bool SDL_SetCurrentThreadPriority(SDL_ThreadPriority) { return true; }

// --- errors ---
const char* SDL_GetError(void) { return g_error.c_str(); }
bool SDL_SetError(SDL_PRINTF_FORMAT_STRING const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    g_error = buf;
    return false;
}
bool SDL_ClearError(void) {
    g_error.clear();
    return true;
}

// --- memory, misc ---
void SDL_free(void* mem) { std::free(mem); }
Uint32 SDL_rand_bits(void) { return (Uint32(std::rand()) << 16) ^ Uint32(std::rand()); }
bool SDL_OpenURL(const char*) { return SDL_SetError("No web browser from DuskOnPS3"); }

// --- paths and the file system ---
char* SDL_GetPrefPath(const char*, const char*) {
    mkdir("/dev_hdd0/game/DUSK00001/USRDIR", 0777);
    return strdup(AppDir);
}
const char* SDL_GetBasePath(void) { return AppDir; }
const char* SDL_GetUserFolder(SDL_Folder) { return AppDir; }
bool SDL_CreateDirectory(const char* path) {
    if (!path) return SDL_SetError("null path");
    std::string p(path);
    for (size_t i = 1; i < p.size(); ++i) {
        if (p[i] == '/') {
            const std::string part = p.substr(0, i);
            mkdir(part.c_str(), 0777);
        }
    }
    if (mkdir(p.c_str(), 0777) == 0 || errno == EEXIST) return true;
    struct stat st;
    if (stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) return true;
    return SDL_SetError("mkdir %s failed (%d)", path, errno);
}
bool SDL_GetPathInfo(const char* path, SDL_PathInfo* info) {
    struct stat st;
    if (!path || stat(path, &st) != 0) {
        if (info) std::memset(info, 0, sizeof *info);
        return SDL_SetError("Can't stat %s", path ? path : "(null)");
    }
    if (info) {
        info->type = S_ISDIR(st.st_mode) ? SDL_PATHTYPE_DIRECTORY
                     : S_ISREG(st.st_mode) ? SDL_PATHTYPE_FILE
                                           : SDL_PATHTYPE_OTHER;
        info->size = Uint64(st.st_size);
        info->create_time = info->modify_time = info->access_time = 0;
    }
    return true;
}
bool SDL_RemovePath(const char* path) {
    if (path && (unlink(path) == 0 || rmdir(path) == 0)) return true;
    return SDL_SetError("Can't remove %s", path ? path : "(null)");
}
bool SDL_RenamePath(const char* oldpath, const char* newpath) {
    if (oldpath && newpath && std::rename(oldpath, newpath) == 0) return true;
    // lv2 rename does not replace an existing file: remove the target and try again.
    if (oldpath && newpath) {
        unlink(newpath);
        if (std::rename(oldpath, newpath) == 0) return true;
    }
    return SDL_SetError("Can't rename %s", oldpath ? oldpath : "(null)");
}

// --- IO streams ---
SDL_IOStream* SDL_IOFromFile(const char* file, const char* mode) {
    FILE* f = (file && mode) ? std::fopen(file, mode) : nullptr;
    if (!f) {
        SDL_SetError("Couldn't open %s", file ? file : "(null)");
        return nullptr;
    }
    return new SDL_IOStream{f, SDL_IO_STATUS_READY};
}
bool SDL_CloseIO(SDL_IOStream* ctx) {
    if (!ctx) return false;
    const bool ok = std::fclose(ctx->file) == 0;
    delete ctx;
    return ok;
}
size_t SDL_ReadIO(SDL_IOStream* ctx, void* ptr, size_t size) {
    if (!ctx) return 0;
    const size_t n = std::fread(ptr, 1, size, ctx->file);
    if (n < size) ctx->status = std::ferror(ctx->file) ? SDL_IO_STATUS_ERROR : SDL_IO_STATUS_EOF;
    return n;
}
size_t SDL_WriteIO(SDL_IOStream* ctx, const void* ptr, size_t size) {
    if (!ctx) return 0;
    const size_t n = std::fwrite(ptr, 1, size, ctx->file);
    if (n < size) ctx->status = SDL_IO_STATUS_ERROR;
    return n;
}
Sint64 SDL_SeekIO(SDL_IOStream* ctx, Sint64 offset, SDL_IOWhence whence) {
    if (!ctx) return -1;
    const int w = whence == SDL_IO_SEEK_SET ? SEEK_SET : whence == SDL_IO_SEEK_CUR ? SEEK_CUR : SEEK_END;
    if (std::fseek(ctx->file, long(offset), w) != 0) return -1;
    ctx->status = SDL_IO_STATUS_READY;
    return Sint64(std::ftell(ctx->file));
}
Sint64 SDL_TellIO(SDL_IOStream* ctx) { return ctx ? Sint64(std::ftell(ctx->file)) : -1; }
Sint64 SDL_GetIOSize(SDL_IOStream* ctx) {
    if (!ctx) return -1;
    const long here = std::ftell(ctx->file);
    std::fseek(ctx->file, 0, SEEK_END);
    const long size = std::ftell(ctx->file);
    std::fseek(ctx->file, here, SEEK_SET);
    return Sint64(size);
}
bool SDL_FlushIO(SDL_IOStream* ctx) { return ctx && std::fflush(ctx->file) == 0; }
SDL_IOStatus SDL_GetIOStatus(SDL_IOStream* ctx) { return ctx ? ctx->status : SDL_IO_STATUS_ERROR; }

static bool read_le(SDL_IOStream* src, void* out, size_t n) {
    unsigned char b[8];
    if (SDL_ReadIO(src, b, n) != n) return false;
    uint64_t v = 0;
    for (size_t i = 0; i < n; ++i) v |= uint64_t(b[i]) << (8 * i);
    switch (n) {
    case 1: *static_cast<Uint8*>(out) = Uint8(v); break;
    case 2: *static_cast<Uint16*>(out) = Uint16(v); break;
    case 4: *static_cast<Uint32*>(out) = Uint32(v); break;
    }
    return true;
}
static bool write_le(SDL_IOStream* dst, uint64_t v, size_t n) {
    unsigned char b[8];
    for (size_t i = 0; i < n; ++i) b[i] = static_cast<unsigned char>(v >> (8 * i));
    return SDL_WriteIO(dst, b, n) == n;
}
bool SDL_ReadU8(SDL_IOStream* src, Uint8* value) { return read_le(src, value, 1); }
bool SDL_ReadU16LE(SDL_IOStream* src, Uint16* value) { return read_le(src, value, 2); }
bool SDL_ReadU32LE(SDL_IOStream* src, Uint32* value) { return read_le(src, value, 4); }
bool SDL_WriteU8(SDL_IOStream* dst, Uint8 value) { return write_le(dst, value, 1); }
bool SDL_WriteU16LE(SDL_IOStream* dst, Uint16 value) { return write_le(dst, value, 2); }
bool SDL_WriteU32LE(SDL_IOStream* dst, Uint32 value) { return write_le(dst, value, 4); }
bool SDL_WriteS32LE(SDL_IOStream* dst, Sint32 value) { return write_le(dst, Uint32(value), 4); }

// --- audio ---
// Dusklight's sound runs from SDL's stream callback: each time the device wants samples, the game's
// DSP emulation renders the next frames (DuskAudioSystem.cpp GetNewAudio) and hands them back through
// SDL_PutAudioStreamData. Here a PS3 thread is the device: it keeps a cellAudio port's ring of 256-frame
// blocks filled a few blocks ahead of the hardware's read position, calling the callback whenever it
// needs more samples. The hardware's pace (48 kHz) drives the game's sound engine, as on the desktop.
// Without cellAudio (port open failed) the thread paces the callback by the clock and drops the samples.
} // extern "C"

#include <audio/audio.h>

struct SDL_AudioStream {
    SDL_AudioSpec spec{};
    SDL_AudioStreamCallback callback = nullptr;
    void* userdata = nullptr;
    pthread_t thread{};
    std::atomic<bool> quit{false};
    std::atomic<bool> playing{false};
    std::atomic<uint64_t> bytesIn{0};
    // Rendered samples waiting for a block (interleaved floats, spec.channels per frame).
    std::vector<float> pending;
    size_t pendingHead = 0;
};

namespace {
constexpr int kBlocks = AUDIO_BLOCK_16;
constexpr int kAhead = 6; // blocks queued ahead of the hardware (6 x 5.3 ms)

bool g_audioInit = false;

void clock_paced(SDL_AudioStream* st) {
    const int frameBytes = int(sizeof(float)) * (st->spec.channels > 0 ? st->spec.channels : 2);
    const int rate = st->spec.freq > 0 ? st->spec.freq : 48000;
    uint64_t last = SDL_GetTicksNS();
    int64_t credit = 0;
    while (!st->quit.load()) {
        usleep(5000);
        const uint64_t now = SDL_GetTicksNS();
        const uint64_t elapsed = now - last;
        last = now;
        if (!st->playing.load() || !st->callback) continue;
        credit += int64_t(elapsed * uint64_t(rate) / SDL_NS_PER_SECOND);
        if (credit > rate / 10) credit = rate / 10;
        if (credit <= 0) continue;
        const uint64_t before = st->bytesIn.load();
        st->pending.clear();
        st->pendingHead = 0;
        st->callback(st->userdata, st, int(credit) * frameBytes, int(credit) * frameBytes);
        credit -= int64_t((st->bytesIn.load() - before) / uint64_t(frameBytes));
    }
}

void* audio_pump(void* arg) {
    auto* st = static_cast<SDL_AudioStream*>(arg);
    const int ch = st->spec.channels > 0 ? st->spec.channels : 2;
    const int portCh = ch <= 2 ? AUDIO_PORT_2CH : AUDIO_PORT_8CH;
    if (!g_audioInit) g_audioInit = audioInit() == 0;
    audioPortParam param{};
    param.numChannels = portCh;
    param.numBlocks = kBlocks;
    param.attrib = AUDIO_PORT_INITLEVEL;
    param.level = 1.0f;
    u32 port = 0;
    audioPortConfig config{};
    if (!g_audioInit || audioPortOpen(&param, &port) != 0 || audioGetPortConfig(port, &config) != 0 ||
        audioPortStart(port) != 0) {
        tp3::log_line("audio: no cellAudio port; sound engine paced by the clock, no output");
        clock_paced(st);
        return nullptr;
    }
    tp3::log_line("audio: cellAudio port %u, %d channels from the game's %d, %d blocks", unsigned(port),
                  portCh, ch, kBlocks);
    auto* data = reinterpret_cast<float*>(uintptr_t(config.audioDataStart));
    const volatile u64* readIndex = reinterpret_cast<const volatile u64*>(uintptr_t(config.readIndex));
    const size_t blockFloats = size_t(AUDIO_BLOCK_SAMPLES) * portCh;
    std::memset(data, 0, blockFloats * kBlocks * sizeof(float));
    uint64_t next = (*readIndex + 1) % kBlocks;
    uint64_t reported = 0, underruns = 0;
    while (!st->quit.load()) {
        const uint64_t cur = *readIndex;
        const uint64_t ahead = (next + kBlocks - cur) % kBlocks;
        if (ahead >= kAhead) {
            usleep(1000);
            continue;
        }
        float* block = data + next * blockFloats;
        if (!st->playing.load() || !st->callback) {
            std::memset(block, 0, blockFloats * sizeof(float));
        } else {
            const size_t want = size_t(AUDIO_BLOCK_SAMPLES) * ch;
            // Render until a block's worth is waiting (the callback renders whole DSP subframes).
            for (int tries = 0; st->pending.size() - st->pendingHead < want && tries < 8; tries++) {
                const int need = int((want - (st->pending.size() - st->pendingHead)) * sizeof(float));
                st->callback(st->userdata, st, need, need);
            }
            const size_t have = st->pending.size() - st->pendingHead;
            const float* src = st->pending.data() + st->pendingHead;
            const size_t frames = (have < want ? have : want) / ch;
            if (frames < size_t(AUDIO_BLOCK_SAMPLES)) underruns++;
            for (size_t f = 0; f < size_t(AUDIO_BLOCK_SAMPLES); f++) {
                for (int c = 0; c < portCh; c++) {
                    block[f * portCh + c] = (f < frames && c < ch) ? src[f * ch + c] : 0.0f;
                }
            }
            st->pendingHead += frames * ch;
            if (st->pendingHead > 16384) {
                st->pending.erase(st->pending.begin(), st->pending.begin() + long(st->pendingHead));
                st->pendingHead = 0;
            }
        }
        next = (next + 1) % kBlocks;
        const uint64_t now = SDL_GetTicksNS();
        if (now - reported > 30ull * SDL_NS_PER_SECOND) {
            reported = now;
            tp3::log_line("audio: %llu KiB played, %llu short blocks",
                          (unsigned long long)(st->bytesIn.load() >> 10), (unsigned long long)underruns);
        }
    }
    audioPortStop(port);
    audioPortClose(port);
    return nullptr;
}
}  // namespace

extern "C" {
SDL_AudioStream* SDL_OpenAudioDeviceStream(SDL_AudioDeviceID, const SDL_AudioSpec* spec,
                                           SDL_AudioStreamCallback callback, void* userdata) {
    auto* st = new SDL_AudioStream;
    if (spec) st->spec = *spec;
    st->callback = callback;
    st->userdata = userdata;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 512 * 1024); // renders the game's DSP mix
    if (pthread_create(&st->thread, &attr, audio_pump, st) != 0) {
        pthread_attr_destroy(&attr);
        delete st;
        SDL_SetError("Couldn't start the audio thread");
        return nullptr;
    }
    pthread_attr_destroy(&attr);
    tp3::log_line("audio: stream %d ch %d Hz",
                  st->spec.channels, st->spec.freq);
    return st;
}
void SDL_DestroyAudioStream(SDL_AudioStream* st) {
    if (!st) return;
    st->quit = true;
    pthread_join(st->thread, nullptr);
    delete st;
}
bool SDL_PutAudioStreamData(SDL_AudioStream* st, const void* buf, int len) {
    if (!st) return false;
    if (len <= 0) return true;
    st->bytesIn += uint64_t(len);
    const auto* f = static_cast<const float*>(buf);
    st->pending.insert(st->pending.end(), f, f + size_t(len) / sizeof(float));
    return true;
}
bool SDL_PauseAudioStreamDevice(SDL_AudioStream* st) {
    if (!st) return false;
    st->playing = false;
    return true;
}
bool SDL_ResumeAudioStreamDevice(SDL_AudioStream* st) {
    if (!st) return false;
    st->playing = true;
    return true;
}

// --- keyboard, mouse, sensors, clipboard ---
const bool* SDL_GetKeyboardState(int* numkeys) {
    static bool keys[SDL_SCANCODE_COUNT];
    if (numkeys) *numkeys = SDL_SCANCODE_COUNT;
    return keys;
}
SDL_MouseButtonFlags SDL_GetMouseState(float* x, float* y) {
    if (x) *x = 0.f;
    if (y) *y = 0.f;
    return 0;
}
SDL_SensorID* SDL_GetSensors(int* count) {
    if (count) *count = 0;
    return static_cast<SDL_SensorID*>(std::calloc(1, sizeof(SDL_SensorID)));
}
void SDL_UpdateSensors(void) {}
bool SDL_HasClipboardText(void) { return false; }
char* SDL_GetClipboardText(void) { return strdup(""); }
bool SDL_SetClipboardText(const char*) { return true; }

// --- properties ---
SDL_PropertiesID SDL_CreateProperties(void) {
    static SDL_PropertiesID next = 1;
    return next++;
}
void SDL_DestroyProperties(SDL_PropertiesID) {}
bool SDL_SetBooleanProperty(SDL_PropertiesID, const char*, bool) { return true; }
bool SDL_SetNumberProperty(SDL_PropertiesID, const char*, Sint64) { return true; }
bool SDL_SetStringProperty(SDL_PropertiesID, const char*, const char*) { return true; }
bool SDL_GetBooleanProperty(SDL_PropertiesID, const char*, bool default_value) { return default_value; }

}  // extern "C"
