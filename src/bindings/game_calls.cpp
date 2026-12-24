// The 3DS functions libimamura provides, as the game's code calls them: with its structures, its handles and the 3DS's
// result codes. Each is written under its address, and tools/bindings.py looks up the name mm3d-decomp has for it.
//
// These take the place of src/sdk/ and src/game/unsorted/os_critical_section.cpp in mm3d-decomp, which define some of
// the same functions and must not be linked with them.
#include <cstdio>

#include "compat/system_calls.h"
#include "imamura/input.h"
#include "imamura/os.h"
#include "imamura/video.h"

#include "game_names.inc"

#define GAME_FUNCTION(address, result, parameters) extern "C" result GAME_NAME_##address parameters

using namespace SystemCalls;

// The game's locks and light events are the same bytes as the library's.
using Imamura::LightEvent;
using Imamura::Lock;

// The program and its threads

GAME_FUNCTION(0x00103ECC, void, ()) {
    Imamura::ExitProgram(0);
}

GAME_FUNCTION(0x0014C210, void, (int reason)) {
    char report[64];
    std::snprintf(report, sizeof(report), "The game stopped itself, for reason %d.", reason);
    Imamura::StopWithReport(report);
}

GAME_FUNCTION(0x0010FDE0, int, (unsigned int* number, unsigned int thread)) {
    *number = Imamura::GetThreadNumber(thread);
    return *number != 0 ? kSuccess : kInvalidHandle;
}

GAME_FUNCTION(0x00151B7C, void, (long long nanoseconds)) {
    Imamura::SleepFor(nanoseconds);
}

struct GameThread {
    unsigned int handle;
    bool hasEnded;
    bool unknown;
};

// Waits for the thread to end. The game stops when that fails.
GAME_FUNCTION(0x00151B44, void, (GameThread* thread)) {
    if (!thread->hasEnded) {
        if (Imamura::Wait(thread->handle, Imamura::kForever) == Imamura::kBadHandle) {
            Imamura::StopWithReport("The game waited for a thread that does not exist.");
        }
        thread->hasEnded = true;
    }
}

// Handles

GAME_FUNCTION(0x0011D8A4, int, (unsigned int* copy, unsigned int handle)) {
    *copy = Imamura::CopyHandle(handle);
    return *copy != 0 ? kSuccess : kInvalidHandle;
}

GAME_FUNCTION(0x001BED60, int, (unsigned int* event, int kind)) {
    if (kind != 0 && kind != 1) {
        return kInvalidEnumValue;
    }
    *event = Imamura::NewEvent(kind == 1);
    return kSuccess;
}

GAME_FUNCTION(0x00182534, int, (int* index, const unsigned int* handles, int count, bool all, long long nanoseconds)) {
    switch (Imamura::WaitMany(handles, count, all, nanoseconds, index)) {
        case Imamura::kSignalled:
            return kSuccess;
        case Imamura::kTimedOut:
            return kTimedOut;
        default:
            return kInvalidHandle;
    }
}

// Locks and light events

GAME_FUNCTION(0x0013C6AC, void, (Lock* lock)) {
    Imamura::InitLock(lock);
}

GAME_FUNCTION(0x00192BE0, void, (Lock* lock)) {
    Imamura::EnterLock(lock);
}

GAME_FUNCTION(0x0012DA10, bool, (Lock* lock)) {
    return Imamura::TryEnterLock(lock);
}

GAME_FUNCTION(0x00192C40, void, (Lock* lock)) {
    Imamura::LeaveLock(lock);
}

GAME_FUNCTION(0x0017A7F8, void, (LightEvent* event, bool sticky)) {
    Imamura::InitLightEvent(event, sticky);
}

GAME_FUNCTION(0x0017A900, void, (LightEvent* event)) {
    Imamura::SignalLightEvent(event);
}

GAME_FUNCTION(0x0016209C, void, (LightEvent* event)) {
    Imamura::ClearLightEvent(event);
}

GAME_FUNCTION(0x0017A82C, void, (LightEvent* event)) {
    Imamura::WaitLightEvent(event);
}

GAME_FUNCTION(0x001517C0, int, (LightEvent* event)) {
    return Imamura::TryWaitLightEvent(event);
}

// Screens

// The argument says which screens to wait for. Both start a frame together here.
GAME_FUNCTION(0x00137634, void, (int)) {
    Imamura::WaitForNextFrame();
}

GAME_FUNCTION(0x00154020, void, ()) {
    Imamura::SetScreensBlack(false);
}

// Touch and motion. The library has one of each sensor, so the reader the game passes says nothing.

struct GameTouch {
    unsigned short x;
    unsigned short y;
    bool isTouched;
    char unknown[3];
};

// Returns whether there was anything new to read.
GAME_FUNCTION(0x00122650, bool, (void*, GameTouch* touch)) {
    Imamura::TouchState state;
    Imamura::ReadTouch(&state);
    touch->x = static_cast<unsigned short>(state.x);
    touch->y = static_cast<unsigned short>(state.y);
    touch->isTouched = state.isTouched;
    return true;
}

struct GameMotion {
    float speed[3];
    float angle[3];
    float direction[9];
};

// The game only uses the direction.
GAME_FUNCTION(0x001144EC, bool, (void*, GameMotion* motion)) {
    Imamura::MotionState state;
    Imamura::ReadMotion(&state);
    *motion = {};
    for (int i = 0; i < 9; i++) {
        motion->direction[i] = state.direction[i];
    }
    return true;
}

GAME_FUNCTION(0x00114870, void, (void*)) {
    Imamura::ResetMotion();
}

GAME_FUNCTION(0x00108500, void, (void*)) {
    Imamura::SetMotionZeroPlay(true);
}

GAME_FUNCTION(0x0010850C, void, (void*)) {
    Imamura::SetMotionZeroDrift(true);
}
