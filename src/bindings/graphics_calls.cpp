// The functions of Nintendo's graphics library that the game calls. They keep what the library keeps, as far as the
// game sees it, and leave the drawing to libimamura. Each does what the function at its address does.
//
// The state is under the names mm3d-decomp has for it, because the game's code uses some of it, too. A case the game
// never asks for stops the program with a report.
//
// These take the place of run_command_list.cpp and of FUN_00148a14 in src/sdk/ of mm3d-decomp.
#include <cstdio>
#include <map>

#include "bindings/game_types.h"
#include "imamura/memory.h"
#include "imamura/os.h"

#include "game_names.inc"

#define GAME_FUNCTION(address, result, parameters) extern "C" result GAME_NAME_##address parameters
// One of the game's own that is called here
#define GAME_CODE(address, result, parameters) extern "C" result GAME_NAME_##address parameters

GAME_CODE(0x0013F384, int, ()); // whether the game gives up a part of the video memory

GameGraphics gNngxState;
GameAllocator D_006A3DB0;

namespace {

// OpenGL's and the library's numbers for what the game asks for
enum : unsigned int {
    kVideoMemoryA = 0x20000,
    kVideoMemoryB = 0x30000,

    kTopScreen = 0x400,
    kTopScreenRight = 0x401, // for the right eye
    kTouchScreen = 0x410,
    kScreenAddress = 0x600,
};

void Refuse(const char* function, unsigned int number) {
    char report[96];
    std::snprintf(report, sizeof(report), "The game asked %s for 0x%X, which it is not known to do.", function, number);
    Imamura::StopWithReport(report);
}

// The 3DS's address of a place in the graphics memory, for the numbers of 32 bits the game keeps. Its own code turns
// them into the chip's by adding what this takes away (0x13EF14).
unsigned int GetGameAddress(const void* pointer) {
    if (!pointer) {
        return 0;
    }
    const unsigned int address = Imamura::GetGraphicsAddress(pointer);
    if (address == 0) {
        Imamura::StopWithReport("The game gave the graphics chip memory that it can't reach.");
    }
    return address >= Imamura::kMainMemory ? address - 0xC000000 : address + 0x7000000;
}

// Names that are taken stay taken. The library starts with 1 (0x11B184).
std::map<unsigned int, GameScreenBuffer> screenBuffers;
unsigned int nextScreenBuffer = 1;

} // namespace

// Video memory

GAME_FUNCTION(0x0014867C, char*, (int place)) {
    unsigned int offset = 0;
    switch (place) {
        case kVideoMemoryA:
            offset = GAME_NAME_0x0013F384() ? 0x180000 : 0;
            break;
        case kVideoMemoryB:
            offset = GAME_NAME_0x0013F384() ? 0x380000 : 0x300000;
            break;
        default:
            Refuse("0x14867C", static_cast<unsigned int>(place));
    }
    return static_cast<char*>(Imamura::GetGraphicsMemory(Imamura::kVideoMemory + offset, 1));
}

// The screens

GAME_FUNCTION(0x0011ADD0, void, (unsigned int screen)) {
    switch (screen) {
        case kTopScreen:
            gNngxState.screen = 0;
            break;
        case kTopScreenRight:
            gNngxState.screen = 1;
            break;
        case kTouchScreen:
            gNngxState.screen = 2;
            break;
        default:
            Refuse("0x11ADD0", screen);
    }
}

GAME_FUNCTION(0x001297D8, void, (int count, unsigned int* names)) {
    for (int i = 0; i < count; i++) {
        while (screenBuffers.contains(nextScreenBuffer)) {
            nextScreenBuffer++;
        }
        names[i] = nextScreenBuffer++;
        screenBuffers[names[i]].name = names[i];
    }
}

GAME_FUNCTION(0x00129288, void, (unsigned int name)) {
    GameScreenBuffer* buffer = nullptr;
    if (name != 0) {
        buffer = &screenBuffers[name];
        buffer->name = name;
    }
    gNngxState.screenBuffers[gNngxState.screen] = buffer;
}

GAME_FUNCTION(0x00129910, void, (unsigned int what, unsigned int* value)) {
    const GameScreenBuffer* buffer = gNngxState.screenBuffers[gNngxState.screen];
    if (what != kScreenAddress || !buffer) {
        Refuse("0x129910", what);
        return;
    }
    *value = GetGameAddress(buffer->data);
}
