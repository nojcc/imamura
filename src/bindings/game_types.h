// The game's structures that its calls to libimamura pass, for game_calls.cpp and graphics_calls.cpp. layouts.cpp checks
// them against mm3d-decomp's own.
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

// The functions the graphics library takes and gives back memory with, which the game hands it when it starts.
struct GameAllocator {
    void* (*allocate)(unsigned int place, unsigned int kind, unsigned int name, unsigned int size);
    void (*release)(unsigned int place, unsigned int kind, unsigned int name, void* memory);
};

// A finished picture for a screen
struct GameScreenBuffer {
    unsigned int name;
    void* data;
    unsigned int format;
    int width;
    int height;
    unsigned int place;
};

// One thing for the graphics chip to do. What the values mean depends on the kind. Addresses are the 3DS's.
struct GameCommandRequest {
    unsigned char kind;
    char unknown01[0x3];
    unsigned int values[6];
};

// A buffer of commands for the graphics chip, and what is to be done with them and besides them, in order
struct GameCommandList {
    unsigned int name;
    unsigned int buffer; // the 3DS's address
    unsigned int size;
    unsigned int used; // as it was when the library last looked
    unsigned int unknown10;
    unsigned int start; // where the commands start that no request has yet
    GameCommandRequest* requests;
    unsigned int requestCapacity;
    int requestCount;
    int requestsStarted;
    int requestsDone;
    unsigned int state;
    char unknown30[0x8];
    unsigned int unknown38;
    unsigned char unknown3C;
    unsigned char unknown3D;
    char unknown3E[0x6];
};

// What the graphics library remembers. The game's own code reads and changes some of it.
// Memory for vertices or indices. Only the fields that the game's own code reads (0x148234) are at its places.
struct GameBuffer {
    unsigned int address; // the 3DS's
    char unknown04[0x8];
    unsigned int size;
    unsigned int usage;
    unsigned int location; // where the game wants it
    void* memory;
};

struct GameBufferName {
    unsigned int name;
    unsigned int kind;
    GameBuffer* buffer;
};

// The buffers that the game works on now
struct GameBuffers {
    char unknown000[0x808];
    GameBufferName* vertices;
    GameBufferName* indices;
};

struct GameGraphics {
    char unknown000[0x8];
    int width;
    char unknown00C[0x5];
    bool isBusy;
    bool isStarted; // requests added to the list that runs are done at once
    char unknown013[0x89];
    GameCommandList* boundList; // what the game adds commands and requests to
    GameCommandList* runningList;
    char unknown0A4[0x80];
    int screen; // which of the three below the next functions are about
    GameScreenBuffer* screenBuffers[3];
    unsigned int unknown134[3];
    unsigned int unknown140[3];
    char unknown14C[0x8];
    int unknown154;
    int unknown158;
    void (*unknown15C)(unsigned int);
    void (*unknown160)(unsigned int);
    unsigned int mode;
    char unknown168[0x8];
    void (*unknown170)();
    char unknown174[0x4];
    long long timeLimit;
};
