// SDL3's gamepad API answered by the PS3's pads (cellPad through PSL1GHT's ioPad).
//
// Aurora (lib/input.cpp, lib/dolphin/pad/pad.cpp) reads controllers as SDL gamepads: it opens one
// when SDL reports it added, then asks for buttons and axes each PADRead. Here each connected pad port
// is an SDL gamepad of type SDL_GAMEPAD_TYPE_PS3 (so Aurora picks its PS3 default mapping), instance
// id port + 1, player index = the order it connected in (the first pad is GameCube port 1).
// tp3_pad_poll, called from the event pump (aurora/window_ps3.cpp) once a frame, reads the pads and
// reports pads that came and went.
//
// The reading follows melee-ps3's ps3/pad/pad_cell.c (pressure mode on, data kept while a pad sends
// no new packet). GPL-2.0.
#include "compat/pad_ps3.hpp"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_guid.h>
#include <SDL3/SDL_joystick.h>
#include <SDL3/SDL_power.h>
#include <SDL3/SDL_sensor.h>
#include <SDL3/SDL_timer.h>

#include <io/pad.h>

#include <cstring>

#include "runtime/log.hpp"

struct SDL_Gamepad {
    int port = -1;
    bool open = false;
    bool connected = false;
    int player = -1;
    padData data{};
    bool pressureOn = false;
    uint64_t rumbleUntil = 0;
};

namespace {
constexpr int kPorts = 7;
SDL_Gamepad g_pads[kPorts];
bool g_init = false;

SDL_Gamepad* from_id(SDL_JoystickID id) {
    return id >= 1 && id <= kPorts ? &g_pads[id - 1] : nullptr;
}

int player_free(int want) {
    for (int p = want;; p++) {
        bool used = false;
        for (auto& g : g_pads)
            if (g.connected && g.player == p) used = true;
        if (!used) return p;
    }
}

Sint16 stick(int v) { // 0..255, 128 centre -> SDL -32768..32767
    const int s = (v - 128) * 256;
    return Sint16(s > 32767 ? 32767 : s < -32768 ? -32768 : s);
}
Sint16 trigger(int v) { return Sint16(v * 32767 / 255); }

void set_rumble(SDL_Gamepad& g, Uint16 low, Uint16 high) {
    padActParam act;
    std::memset(&act, 0, sizeof act);
    act.small_motor = high > 0 ? 1 : 0;
    act.large_motor = low >> 8;
    ioPadSetActDirect(u32(g.port), &act);
}
} // namespace

// runtime/debug_keys.cpp: SELECT + L1 / R1 / L2 / R2 (graphics switches); weak for the probe link.
extern "C" __attribute__((weak)) void tp3_debug_key(int key);

namespace {
void debug_keys(const SDL_Gamepad& g) {
    static bool held[7];
    const padData& d = g.data;
    const bool on[7] = {d.BTN_SELECT && d.BTN_L1, d.BTN_SELECT && d.BTN_R1, d.BTN_SELECT && d.BTN_L2,
                        d.BTN_SELECT && d.BTN_R2, d.BTN_SELECT && d.BTN_TRIANGLE, d.BTN_SELECT && d.BTN_SQUARE,
                        d.BTN_SELECT && d.BTN_START};
    for (int k = 0; k < 7; k++) {
        if (on[k] && !held[k] && tp3_debug_key) tp3_debug_key(k);
        held[k] = on[k];
    }
}
} // namespace

int tp3_pad_poll(Tp3PadChange* out, int max) {
    int n = 0;
    if (!g_init) {
        ioPadInit(kPorts);
        g_init = true;
        for (int i = 0; i < kPorts; i++) g_pads[i].port = i;
    }
    padInfo info;
    if (ioPadGetInfo(&info) != 0) return 0;
    const uint64_t now = SDL_GetTicks();
    for (int i = 0; i < kPorts; i++) {
        SDL_Gamepad& g = g_pads[i];
        const bool on = info.status[i] != 0;
        if (on != g.connected) {
            g.connected = on;
            g.pressureOn = false;
            std::memset(&g.data, 0, sizeof g.data);
            if (on) {
                g.player = player_free(0);
                tp3::log_line("pad: DualShock connected on port %d (game controller %d)", i + 1, g.player + 1);
            } else {
                tp3::log_line("pad: port %d disconnected", i + 1);
                g.player = -1;
            }
            if (n < max) out[n++] = Tp3PadChange{on, SDL_JoystickID(i + 1)};
        }
        if (!on) continue;
        if (!g.pressureOn) {
            ioPadSetPressMode(u32(i), 1);
            g.pressureOn = true;
        }
        padData d;
        if (ioPadGetData(u32(i), &d) == 0 && d.len > 0) g.data = d;
        if (g.player == 0) debug_keys(g);
        if (g.rumbleUntil != 0 && now >= g.rumbleUntil) {
            g.rumbleUntil = 0;
            set_rumble(g, 0, 0);
        }
    }
    return n;
}

extern "C" {
int SDL_AddGamepadMappingsFromFile(const char*) { return 0; }
SDL_Gamepad* SDL_OpenGamepad(SDL_JoystickID id) {
    SDL_Gamepad* g = from_id(id);
    if (!g || !g->connected) {
        SDL_SetError("No pad on that port");
        return nullptr;
    }
    g->open = true;
    return g;
}
void SDL_CloseGamepad(SDL_Gamepad* g) {
    if (g) g->open = false;
}
bool SDL_GamepadConnected(SDL_Gamepad* g) { return g && g->connected; }
bool SDL_GamepadHasSensor(SDL_Gamepad*, SDL_SensorType) { return false; }

bool SDL_GetGamepadButton(SDL_Gamepad* g, SDL_GamepadButton b) {
    if (!g || !g->connected) return false;
    const padData& d = g->data;
    switch (b) {
    case SDL_GAMEPAD_BUTTON_SOUTH: return d.BTN_CROSS;
    case SDL_GAMEPAD_BUTTON_EAST: return d.BTN_CIRCLE;
    case SDL_GAMEPAD_BUTTON_WEST: return d.BTN_SQUARE;
    case SDL_GAMEPAD_BUTTON_NORTH: return d.BTN_TRIANGLE;
    case SDL_GAMEPAD_BUTTON_BACK: return d.BTN_SELECT;
    case SDL_GAMEPAD_BUTTON_START: return d.BTN_START;
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return d.BTN_L3;
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return d.BTN_R3;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return d.BTN_L1;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return d.BTN_R1;
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return d.BTN_UP;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return d.BTN_DOWN;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return d.BTN_LEFT;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return d.BTN_RIGHT;
    default: return false;
    }
}

Sint16 SDL_GetGamepadAxis(SDL_Gamepad* g, SDL_GamepadAxis a) {
    if (!g || !g->connected || g->data.len == 0) return 0;
    const padData& d = g->data;
    const bool pressures = d.len >= 20; // pressure mode sends the pressures after the sticks
    switch (a) {
    case SDL_GAMEPAD_AXIS_LEFTX: return stick(d.ANA_L_H);
    case SDL_GAMEPAD_AXIS_LEFTY: return stick(d.ANA_L_V);
    case SDL_GAMEPAD_AXIS_RIGHTX: return stick(d.ANA_R_H);
    case SDL_GAMEPAD_AXIS_RIGHTY: return stick(d.ANA_R_V);
    case SDL_GAMEPAD_AXIS_LEFT_TRIGGER: return trigger(pressures ? d.PRE_L2 : (d.BTN_L2 ? 255 : 0));
    case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: return trigger(pressures ? d.PRE_R2 : (d.BTN_R2 ? 255 : 0));
    default: return 0;
    }
}

SDL_GamepadButtonLabel SDL_GetGamepadButtonLabel(SDL_Gamepad*, SDL_GamepadButton b) {
    switch (b) {
    case SDL_GAMEPAD_BUTTON_SOUTH: return SDL_GAMEPAD_BUTTON_LABEL_CROSS;
    case SDL_GAMEPAD_BUTTON_EAST: return SDL_GAMEPAD_BUTTON_LABEL_CIRCLE;
    case SDL_GAMEPAD_BUTTON_WEST: return SDL_GAMEPAD_BUTTON_LABEL_SQUARE;
    case SDL_GAMEPAD_BUTTON_NORTH: return SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE;
    default: return SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN;
    }
}
SDL_JoystickConnectionState SDL_GetGamepadConnectionState(SDL_Gamepad* g) {
    return g && g->connected ? SDL_JOYSTICK_CONNECTION_WIRELESS : SDL_JOYSTICK_CONNECTION_INVALID;
}
SDL_Gamepad* SDL_GetGamepadFromID(SDL_JoystickID id) {
    SDL_Gamepad* g = from_id(id);
    return g && g->open ? g : nullptr;
}
SDL_GUID SDL_GetGamepadGUIDForID(SDL_JoystickID id) {
    SDL_GUID guid{};
    // A USB-style GUID: bus 0x03, Sony 054c, DualShock 3 0268; the port keeps pads apart.
    const Uint8 bytes[16] = {0x03, 0x00, 0x00, 0x00, 0x4c, 0x05, 0x00, 0x00,
                             0x68, 0x02, 0x00, 0x00, Uint8(id), 0x00, 0x00, 0x00};
    std::memcpy(guid.data, bytes, sizeof bytes);
    return guid;
}
SDL_JoystickID SDL_GetGamepadID(SDL_Gamepad* g) { return g ? SDL_JoystickID(g->port + 1) : 0; }
SDL_Joystick* SDL_GetGamepadJoystick(SDL_Gamepad* g) { return reinterpret_cast<SDL_Joystick*>(g); }
SDL_JoystickID SDL_GetJoystickID(SDL_Joystick* j) {
    return j ? SDL_JoystickID(reinterpret_cast<SDL_Gamepad*>(j)->port + 1) : 0;
}
const char* SDL_GetGamepadName(SDL_Gamepad* g) { return g ? "DualShock 3" : nullptr; }
const char* SDL_GetGamepadNameForID(SDL_JoystickID id) { return from_id(id) ? "DualShock 3" : nullptr; }
int SDL_GetGamepadPlayerIndex(SDL_Gamepad* g) { return g && g->connected ? g->player : -1; }
bool SDL_SetGamepadPlayerIndex(SDL_Gamepad* g, int index) {
    if (!g) return false;
    g->player = index;
    return true;
}
SDL_PowerState SDL_GetGamepadPowerInfo(SDL_Gamepad*, int* percent) {
    if (percent) *percent = -1;
    return SDL_POWERSTATE_UNKNOWN;
}
Uint16 SDL_GetGamepadVendor(SDL_Gamepad* g) { return g ? 0x054c : 0; }
Uint16 SDL_GetGamepadProduct(SDL_Gamepad* g) { return g ? 0x0268 : 0; }
SDL_GamepadType SDL_GetGamepadType(SDL_Gamepad* g) { return g ? SDL_GAMEPAD_TYPE_PS3 : SDL_GAMEPAD_TYPE_UNKNOWN; }
SDL_PropertiesID SDL_GetGamepadProperties(SDL_Gamepad*) { return 0; } // rumble: Aurora's default (true)
bool SDL_GetGamepadSensorData(SDL_Gamepad*, SDL_SensorType, float*, int) { return false; }
const char* SDL_GetGamepadSerial(SDL_Gamepad*) { return nullptr; }
const char* SDL_GetGamepadStringForAxis(SDL_GamepadAxis) { return nullptr; }
const char* SDL_GetGamepadStringForButton(SDL_GamepadButton) { return nullptr; }
void SDL_GetJoystickGUIDInfo(SDL_GUID guid, Uint16* vendor, Uint16* product, Uint16* version, Uint16* crc16) {
    if (vendor) *vendor = Uint16(guid.data[4] | guid.data[5] << 8);
    if (product) *product = Uint16(guid.data[8] | guid.data[9] << 8);
    if (version) *version = 0;
    if (crc16) *crc16 = 0;
}
bool SDL_RumbleGamepad(SDL_Gamepad* g, Uint16 low, Uint16 high, Uint32 duration_ms) {
    if (!g || !g->connected) return false;
    set_rumble(*g, low, high);
    g->rumbleUntil = (low || high) && duration_ms ? SDL_GetTicks() + duration_ms : 0;
    return true;
}
bool SDL_SetGamepadLED(SDL_Gamepad*, Uint8, Uint8, Uint8) { return false; }
bool SDL_SetGamepadSensorEnabled(SDL_Gamepad*, SDL_SensorType, bool) { return false; }
} // extern "C"
