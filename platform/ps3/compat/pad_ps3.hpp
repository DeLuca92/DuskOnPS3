#pragma once
// The PS3 pads as SDL gamepads (compat/pad_ps3.cpp).
#include <SDL3/SDL_joystick.h>

struct Tp3PadChange {
    bool added;
    SDL_JoystickID id; // port + 1
};

// Reads the pads (call once a frame from the event pump); fills out with pads that came and went.
int tp3_pad_poll(Tp3PadChange* out, int max);
