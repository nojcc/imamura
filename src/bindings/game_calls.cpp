// The 3DS functions libimamura provides, as the game's code calls them: with its structures, its handles and the 3DS's
// result codes. Each is written under its address, and tools/bindings.py looks up the name mm3d-decomp has for it.
//
// These take the place of src/sdk/ and src/game/unsorted/os_critical_section.cpp in mm3d-decomp, which define some of
// the same functions and must not be linked with them.
#include <algorithm>
#include <cstdio>

#include "bindings/files.h"
#include "bindings/game_types.h"
#include "compat/system_calls.h"
#include "imamura/input.h"
#include "imamura/os.h"
#include "imamura/video.h"

#include "game_names.inc"

#define GAME_FUNCTION(address, result, parameters) extern "C" result GAME_NAME_##address parameters

using namespace SystemCalls;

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

// Buttons, touch and motion. The library has one of each, so the reader the game passes says nothing.

namespace {

// What the game sets on its button reader.
struct ButtonReader {
    struct Range {
        int inner;
        int outer;
    };
    // For each DeadZone. The game may only make them narrower.
    static constexpr Range kWidest[] = {{40, 145}, {36, 145}};

    Range ranges[2] = {kWidest[0], kWidest[1]};
    Imamura::DeadZone zone = Imamura::kRoundDeadZone;
    bool hasRead = false;
};

ButtonReader buttonReader;

// SELECT counts as START: the 3DS's reader only tells them apart for a game that asks, and this one does not. Pressing
// one or letting it go counts unless the other is held, and doing it to both at once always does.
unsigned int CountSelectAsStart(unsigned int buttons, unsigned int held) {
    using Imamura::kPadSelect, Imamura::kPadStart;
    const bool isSelect = buttons & kPadSelect;
    const bool isStart = buttons & kPadStart;
    const bool counts = (isSelect && isStart) || (isSelect && !(held & kPadStart)) || (isStart && !(held & kPadSelect));
    return (buttons & ~(kPadSelect | kPadStart)) | (counts ? kPadStart : 0);
}

} // namespace

// Makes the reader, in memory the game has for it.
GAME_FUNCTION(0x001084A8, void*, (void* reader)) {
    buttonReader = {};
    return reader;
}

// The game makes the dead zone round when its main screen opens, and a cross when that closes.
GAME_FUNCTION(0x0010846C, void, (void*, bool isCross)) {
    buttonReader.zone = isCross ? Imamura::kCrossDeadZone : Imamura::kRoundDeadZone;
}

GAME_FUNCTION(0x00114B20, void, (void*, int inner, int outer)) {
    const ButtonReader::Range widest = ButtonReader::kWidest[buttonReader.zone];
    buttonReader.ranges[buttonReader.zone] = {std::max(inner, widest.inner), std::min(outer, widest.outer)};
}

// Returns whether there was anything new to read.
GAME_FUNCTION(0x00121DE0, bool, (void*, GamePad* pad)) {
    Imamura::PadState state;
    Imamura::ReadPad(&state);
    if (!buttonReader.hasRead) { // what is held already when the game starts was not pressed in it
        state.pressed = 0;
        buttonReader.hasRead = true;
    }
    const ButtonReader::Range range = buttonReader.ranges[buttonReader.zone];
    Imamura::ApplyDeadZone(&state, buttonReader.zone, range.inner, range.outer);
    *pad = {};
    pad->x = static_cast<short>(state.x);
    pad->y = static_cast<short>(state.y);
    pad->held = CountSelectAsStart(state.held, state.held);
    pad->pressed = CountSelectAsStart(state.pressed, state.held);
    pad->released = CountSelectAsStart(state.released, state.held);
    return true;
}

// How far the Circle Pad is pushed on one axis, from -1 to 1.
GAME_FUNCTION(0x0012E8D4, float, (void*, short value)) {
    const ButtonReader::Range range = buttonReader.ranges[buttonReader.zone];
    return std::min(static_cast<float>(value) / static_cast<float>(range.outer - range.inner), 1.0f);
}

GAME_FUNCTION(0x0012E8DC, float, (void*, short)) {
    return 0;
}

// Returns whether there was anything new to read.
GAME_FUNCTION(0x00122650, bool, (void*, GameTouch* touch)) {
    Imamura::TouchState state;
    Imamura::ReadTouch(&state);
    touch->x = static_cast<unsigned short>(state.x);
    touch->y = static_cast<unsigned short>(state.y);
    touch->isTouched = state.isTouched;
    return true;
}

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

// Files. The program gives libimamura the folder of the game's own files, "rom", before the game starts. So there is no
// service to talk to and nothing to load first, and the archive has its name before the game gives it that.

GAME_FUNCTION(0x00113174, int, (unsigned int)) {
    return kSuccess;
}

GAME_FUNCTION(0x001131A0, int, (const unsigned int*, int)) {
    return kSuccess;
}

// The memory for the archive, which the game takes from its heap and passes on. It is what the 3DS needs for each file
// and folder that can be open, without the names of the files.
GAME_FUNCTION(0x00112FF0, int, (int files, int folders, bool, const void*)) {
    return files * 32 + folders * 24;
}

GAME_FUNCTION(0x00120FD0, int, (Bindings::GameArchive** archive, int, int, void*, unsigned int, bool, const void*)) {
    *archive = Bindings::GetArchive("rom");
    return *archive ? kSuccess : Bindings::kNoSuchPlace;
}

GAME_FUNCTION(0x00120E74, int, (const char* name, const Bindings::GameArchive* archive, bool, bool)) {
    return archive && archive == Bindings::GetArchive(Bindings::GetPlace(name)) ? kSuccess : Bindings::kNoSuchPlace;
}

GAME_FUNCTION(0x00129FD4, Bindings::GameArchive*, (const char16_t* path)) {
    return Bindings::GetArchive(Bindings::GetPlace(path));
}

GAME_FUNCTION(0x0013C20C, int, (const char* name)) {
    const std::string place = Bindings::GetPlace(name);
    if (!Imamura::IsMounted(place.c_str())) {
        return Bindings::kNoSuchPlace;
    }
    Imamura::UnmountFolder(place.c_str());
    return kSuccess;
}
