// The game's structures that its calls to libimamura pass, for game_calls.cpp. layouts.cpp checks them against
// mm3d-decomp's own.
#pragma once

#include "imamura/os.h"

// The game's locks and light events are the same bytes as the library's.
using Imamura::LightEvent;
using Imamura::Lock;

struct GameThread {
    unsigned int handle;
    bool hasEnded;
    bool unknown;
};

struct GameTouch {
    unsigned short x;
    unsigned short y;
    bool isTouched;
    char unknown[3];
};

// What the button reader gives, which mm3d-decomp does not declare.
struct GamePad {
    short x; // the Circle Pad
    short y;
    short secondX; // the stick of a Circle Pad Pro
    short secondY;
    unsigned int held;
    unsigned int pressed;
    unsigned int released;
    unsigned char battery; // the Circle Pad Pro's
    bool hasSecond;        // whether there is a Circle Pad Pro
};

// A file the game has open. Its Unk13C184File has the object as a number of 32 bits, which has to become one that can
// hold a pointer before the two are joined.
struct GameOpenFile {
    static const unsigned int kNotFlushed = 1; // in the lowest bit of the object's address

    __UINTPTR_TYPE__ object;
    unsigned int positionLow; // where the next bytes go. The 3DS has the two halves at a multiple of 4
    int positionHigh;
    unsigned int sizeLow;
    int sizeHigh;
};

// What the motion reader gives, which mm3d-decomp does not declare.
struct GameMotion {
    float speed[3];
    float angle[3];
    float direction[9];
};
