// The rest of the SDL3 surface the desktop code names, answered for a console with one fixed display
// and no SDL devices:
//   gamepads   no SDL gamepad is ever connected (the DualShock 3 arrives through cellPad, milestone 3)
//   sensors    none
//   window     the full-screen display (runtime/screen.cpp); there is no SDL_Window object
//   surfaces   not created (only desktop UI images use them)
//   dialogs    none: the callback gets SDL's own error answer (NULL file list)
#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_guid.h>
#include <SDL3/SDL_joystick.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_power.h>
#include <SDL3/SDL_sensor.h>
#include <SDL3/SDL_surface.h>
#include <SDL3/SDL_video.h>

#include <cstdio>
#include <cstring>

#include "runtime/screen.hpp"

namespace {
int display_w() { return tp3::screen::width() ? int(tp3::screen::width()) : 1280; }
int display_h() { return tp3::screen::height() ? int(tp3::screen::height()) : 720; }
}  // namespace

extern "C" {

// --- gamepads (none through SDL) ---
int SDL_AddGamepadMappingsFromFile(const char*) { return 0; }
void SDL_CloseGamepad(SDL_Gamepad*) {}
bool SDL_GamepadConnected(SDL_Gamepad*) { return false; }
bool SDL_GamepadHasSensor(SDL_Gamepad*, SDL_SensorType) { return false; }
Sint16 SDL_GetGamepadAxis(SDL_Gamepad*, SDL_GamepadAxis) { return 0; }
bool SDL_GetGamepadButton(SDL_Gamepad*, SDL_GamepadButton) { return false; }
SDL_GamepadButtonLabel SDL_GetGamepadButtonLabel(SDL_Gamepad*, SDL_GamepadButton) {
    return SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN;
}
SDL_JoystickConnectionState SDL_GetGamepadConnectionState(SDL_Gamepad*) {
    return SDL_JOYSTICK_CONNECTION_INVALID;
}
SDL_Gamepad* SDL_GetGamepadFromID(SDL_JoystickID) { return nullptr; }
SDL_GUID SDL_GetGamepadGUIDForID(SDL_JoystickID) { return SDL_GUID{}; }
SDL_JoystickID SDL_GetGamepadID(SDL_Gamepad*) { return 0; }
SDL_Joystick* SDL_GetGamepadJoystick(SDL_Gamepad*) { return nullptr; }
const char* SDL_GetGamepadName(SDL_Gamepad*) { return nullptr; }
const char* SDL_GetGamepadNameForID(SDL_JoystickID) { return nullptr; }
int SDL_GetGamepadPlayerIndex(SDL_Gamepad*) { return -1; }
SDL_PowerState SDL_GetGamepadPowerInfo(SDL_Gamepad*, int* percent) {
    if (percent) *percent = -1;
    return SDL_POWERSTATE_UNKNOWN;
}
Uint16 SDL_GetGamepadProduct(SDL_Gamepad*) { return 0; }
SDL_PropertiesID SDL_GetGamepadProperties(SDL_Gamepad*) { return 0; }
bool SDL_GetGamepadSensorData(SDL_Gamepad*, SDL_SensorType, float*, int) { return false; }
const char* SDL_GetGamepadSerial(SDL_Gamepad*) { return nullptr; }
const char* SDL_GetGamepadStringForAxis(SDL_GamepadAxis) { return nullptr; }
const char* SDL_GetGamepadStringForButton(SDL_GamepadButton) { return nullptr; }
SDL_GamepadType SDL_GetGamepadType(SDL_Gamepad*) { return SDL_GAMEPAD_TYPE_UNKNOWN; }
Uint16 SDL_GetGamepadVendor(SDL_Gamepad*) { return 0; }
void SDL_GetJoystickGUIDInfo(SDL_GUID, Uint16* vendor, Uint16* product, Uint16* version, Uint16* crc16) {
    if (vendor) *vendor = 0;
    if (product) *product = 0;
    if (version) *version = 0;
    if (crc16) *crc16 = 0;
}
SDL_JoystickID SDL_GetJoystickID(SDL_Joystick*) { return 0; }
SDL_Gamepad* SDL_OpenGamepad(SDL_JoystickID) {
    SDL_SetError("No SDL gamepads on the PS3");
    return nullptr;
}
bool SDL_RumbleGamepad(SDL_Gamepad*, Uint16, Uint16, Uint32) { return false; }
bool SDL_SetGamepadLED(SDL_Gamepad*, Uint8, Uint8, Uint8) { return false; }
bool SDL_SetGamepadPlayerIndex(SDL_Gamepad*, int) { return false; }
bool SDL_SetGamepadSensorEnabled(SDL_Gamepad*, SDL_SensorType, bool) { return false; }

// --- GUIDs ---
void SDL_GUIDToString(SDL_GUID guid, char* pszGUID, int cbGUID) {
    if (!pszGUID || cbGUID <= 0) return;
    int o = 0;
    for (int i = 0; i < 16 && o + 2 < cbGUID; ++i) o += std::snprintf(pszGUID + o, cbGUID - o, "%02x", guid.data[i]);
    pszGUID[o < cbGUID ? o : cbGUID - 1] = 0;
}
SDL_GUID SDL_StringToGUID(const char* s) {
    SDL_GUID g{};
    for (int i = 0; s && i < 16 && s[2 * i] && s[2 * i + 1]; ++i) {
        unsigned v = 0;
        std::sscanf(s + 2 * i, "%2x", &v);
        g.data[i] = Uint8(v);
    }
    return g;
}

// --- sensors (none) ---
void SDL_CloseSensor(SDL_Sensor*) {}
bool SDL_GetSensorData(SDL_Sensor*, float*, int) { return false; }
SDL_SensorType SDL_GetSensorTypeForID(SDL_SensorID) { return SDL_SENSOR_INVALID; }
SDL_Sensor* SDL_OpenSensor(SDL_SensorID) {
    SDL_SetError("No sensors on the PS3 build");
    return nullptr;
}

// --- keyboard names ---
const char* SDL_GetScancodeName(SDL_Scancode) { return ""; }

// --- display and window (the full-screen display; no SDL_Window object exists) ---
SDL_DisplayID SDL_GetPrimaryDisplay(void) { return 1; }
SDL_DisplayOrientation SDL_GetCurrentDisplayOrientation(SDL_DisplayID) { return SDL_ORIENTATION_LANDSCAPE; }
SDL_DisplayOrientation SDL_GetNaturalDisplayOrientation(SDL_DisplayID) { return SDL_ORIENTATION_LANDSCAPE; }
SDL_Window* SDL_CreateWindowWithProperties(SDL_PropertiesID) {
    SDL_SetError("No SDL windows on the PS3 (Aurora uses the display directly)");
    return nullptr;
}
void SDL_DestroyWindow(SDL_Window*) {}
float SDL_GetWindowDisplayScale(SDL_Window*) { return 1.f; }
SDL_WindowFlags SDL_GetWindowFlags(SDL_Window*) { return SDL_WINDOW_FULLSCREEN; }
SDL_Window* SDL_GetWindowFromEvent(const SDL_Event*) { return nullptr; }
SDL_WindowID SDL_GetWindowID(SDL_Window*) { return 1; }
bool SDL_GetWindowPosition(SDL_Window*, int* x, int* y) {
    if (x) *x = 0;
    if (y) *y = 0;
    return true;
}
bool SDL_GetWindowSafeArea(SDL_Window*, SDL_Rect* rect) {
    if (rect) *rect = SDL_Rect{0, 0, display_w(), display_h()};
    return true;
}
bool SDL_GetWindowSize(SDL_Window*, int* w, int* h) {
    if (w) *w = display_w();
    if (h) *h = display_h();
    return true;
}
bool SDL_GetWindowSizeInPixels(SDL_Window* window, int* w, int* h) { return SDL_GetWindowSize(window, w, h); }
bool SDL_HideWindow(SDL_Window*) { return true; }
bool SDL_ShowWindow(SDL_Window*) { return true; }
bool SDL_SetWindowSize(SDL_Window*, int, int) { return true; }
bool SDL_SetWindowTitle(SDL_Window*, const char*) { return true; }

// --- surfaces (desktop UI images only) ---
SDL_Surface* SDL_CreateSurface(int, int, SDL_PixelFormat) {
    SDL_SetError("No SDL surfaces on the PS3 build");
    return nullptr;
}
SDL_Surface* SDL_ConvertSurface(SDL_Surface*, SDL_PixelFormat) { return nullptr; }
SDL_Surface* SDL_LoadPNG(const char*) {
    SDL_SetError("No PNG loader on the PS3 build");
    return nullptr;
}
void SDL_DestroySurface(SDL_Surface*) {}
bool SDL_LockSurface(SDL_Surface*) { return false; }
void SDL_UnlockSurface(SDL_Surface*) {}
bool SDL_SetSurfaceBlendMode(SDL_Surface*, SDL_BlendMode) { return false; }
bool SDL_BlitSurfaceScaled(SDL_Surface*, const SDL_Rect*, SDL_Surface*, const SDL_Rect*, SDL_ScaleMode) {
    return false;
}

// --- file dialogs (none on a console) ---
void SDL_ShowOpenFileDialog(SDL_DialogFileCallback callback, void* userdata, SDL_Window*, const SDL_DialogFileFilter*,
                            int, const char*, bool) {
    SDL_SetError("No file dialogs on the PS3");
    if (callback) callback(userdata, nullptr, -1);
}
void SDL_ShowSaveFileDialog(SDL_DialogFileCallback callback, void* userdata, SDL_Window*, const SDL_DialogFileFilter*,
                            int, const char*) {
    SDL_SetError("No file dialogs on the PS3");
    if (callback) callback(userdata, nullptr, -1);
}
void SDL_ShowOpenFolderDialog(SDL_DialogFileCallback callback, void* userdata, SDL_Window*, const char*, bool) {
    SDL_SetError("No file dialogs on the PS3");
    if (callback) callback(userdata, nullptr, -1);
}

}  // extern "C"
