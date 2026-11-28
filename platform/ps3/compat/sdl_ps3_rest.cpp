// The rest of the SDL3 surface the desktop code names, answered for a console with one fixed display
// and no SDL devices:
//   gamepads   in compat/pad_ps3.cpp: the DualShock 3 pads through cellPad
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

// --- gamepads: compat/pad_ps3.cpp (DualShock 3 through cellPad) ---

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
