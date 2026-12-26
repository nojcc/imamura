// The 3DS functions libimamura provides, as the game's code calls them: with its structures, its handles and the 3DS's
// result codes. Each is written under its address, and tools/bindings.py looks up the name mm3d-decomp has for it.
//
// These take the place of src/sdk/ in mm3d-decomp and, in its src/game/unsorted/, of byte_8_of_6b0970_sub.cpp,
// fatal_on_failure.cpp, heap_free.cpp, os_critical_section.cpp, service_request_0016356c.cpp and
// share_of_range_by_type.cpp. Those define some of the same functions and must not be linked with them.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "bindings/files.h"
#include "bindings/game_types.h"
#include "compat/system_calls.h"
#include "imamura/input.h"
#include "imamura/keyboard.h"
#include "imamura/os.h"
#include "imamura/system.h"
#include "imamura/video.h"
#include "imamura/voices.h"

#include "game_names.inc"

#define GAME_FUNCTION(address, result, parameters) extern "C" result GAME_NAME_##address parameters

using namespace SystemCalls;

namespace {

// Chosen here, and not one of the 3DS's: the game only asks whether reading a setting failed.
const int kNoSuchSetting = -1;
// The connection to the Circle Pad Pro is not open.
const int kNoInfrared = static_cast<int>(0xD8210FF8);

// Null when it is not open.
Bindings::GameFile* GetFile(const GameOpenFile& file) {
    return reinterpret_cast<Bindings::GameFile*>(file.object & ~std::uintptr_t{GameOpenFile::kNotFlushed});
}

long long GetPosition(const GameOpenFile& file) {
    return static_cast<long long>(file.positionHigh) << 32 | file.positionLow;
}

void SetPosition(GameOpenFile& file, long long position) {
    file.positionLow = static_cast<unsigned int>(position);
    file.positionHigh = static_cast<int>(position >> 32);
}

} // namespace

// The program and its threads

GAME_FUNCTION(0x00103ECC, void, ()) {
    Imamura::ExitProgram(0);
}

// Prepares the end, and ends the program. The 3DS tells the HOME Menu both times; here there is nobody to tell.
GAME_FUNCTION(0x001246D8, int, (bool)) {
    return kSuccess;
}

GAME_FUNCTION(0x00124488, int, (const void*, int, unsigned int)) {
    Imamura::ExitProgram(0);
    return kSuccess;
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

// Errors. The 3DS shows what went wrong and stays like that until it is turned off.

namespace {

void StopForReason(int reason) {
    char report[64];
    std::snprintf(report, sizeof(report), "The game stopped itself, for reason %d.", reason);
    Imamura::StopWithReport(report);
}

void StopForResult(int result) {
    char report[64];
    std::snprintf(report, sizeof(report), "The game cannot go on after the error 0x%08X.",
                  static_cast<unsigned int>(result));
    Imamura::StopWithReport(report);
}

// The top five bits of a result are its level. Two of them say how things are, and not that something went wrong.
bool IsError(int result) {
    const unsigned int kInfo = 1;
    const unsigned int kStatus = 25;
    const unsigned int level = static_cast<unsigned int>(result) >> 27;
    return level != kInfo && level != kStatus;
}

} // namespace

GAME_FUNCTION(0x0014C210, void, (int reason)) {
    StopForReason(reason);
}

GAME_FUNCTION(0x001622EC, void, ()) {
    StopForReason(0);
}

// The game calls these with a result that is not a success. Some take the place in the code that got it, or the kind of
// report to show.
GAME_FUNCTION(0x00192E1C, void, (int result, unsigned int)) {
    StopForResult(result);
}

GAME_FUNCTION(0x00114420, void, (int result, int, unsigned int)) {
    StopForResult(result);
}

GAME_FUNCTION(0x0013CAF0, void, (int result, unsigned int)) {
    if (IsError(result)) {
        StopForResult(result);
    }
}

GAME_FUNCTION(0x0017A9C8, void, (int result)) {
    if (IsError(result)) {
        StopForResult(result);
    }
}

// Services, which are programs of the 3DS's system that a game sends requests to. There are none here, so opening one
// gives a session that nothing can be sent to. The functions that would send something are replaced as well.

GAME_FUNCTION(0x0015209C, int, ()) {
    return kSuccess;
}

GAME_FUNCTION(0x0016356C, int, (unsigned int* session, const char*, int, int)) {
    *session = 0;
    return kSuccess;
}

GAME_FUNCTION(0x00193954, int, (unsigned int, unsigned int)) {
    return kSuccess;
}

// Opens the one for files.
GAME_FUNCTION(0x00107D7C, void, ()) {
}

// Opens and closes the one for the system's settings.
GAME_FUNCTION(0x001219B4, void, ()) {
}

GAME_FUNCTION(0x00121B8C, void, ()) {
}

// Opens the one that decides what runs in the background, and asks it to leave that to the game.
GAME_FUNCTION(0x00114B88, int, ()) {
    return kSuccess;
}

GAME_FUNCTION(0x00122B88, int, (unsigned int)) {
    return kSuccess;
}

// The pedometer: opens it, and gives the number of footsteps in each hour from a time on. Nobody has
// carried this one.
GAME_FUNCTION(0x00162568, int, ()) {
    return kSuccess;
}

GAME_FUNCTION(0x00162294, void, (unsigned short* counts, unsigned int hours, long long)) {
    std::fill_n(counts, hours, static_cast<unsigned short>(0));
}

// The system's settings

GAME_FUNCTION(0x0012DC84, int, (void* setting, unsigned int size, unsigned int number)) {
    const auto give = [&](const auto& value) {
        if (size != sizeof(value)) {
            return kNoSuchSetting;
        }
        std::memcpy(setting, &value, sizeof(value));
        return kSuccess;
    };
    // What the USA version has. It uses English for any other.
    constexpr Imamura::Language kLanguages[] = {Imamura::kEnglish, Imamura::kFrench, Imamura::kSpanish};
    constexpr unsigned char kStereoSound = 1;
    switch (number) {
        // 0x00050005, for the picture in 3D, was removed and is to be written again.
        case 0x00070001:
            return give(kStereoSound);
        case 0x000A0002:
            return give(static_cast<unsigned char>(Imamura::GetLanguage(kLanguages, 3)));
        default:
            return kNoSuchSetting;
    }
}

GAME_FUNCTION(0x00151BAC, unsigned char, ()) {
    return 1; // the USA
}

// The HOME Menu and the other programs of the 3DS. Here the game is the only one: it always has the screens and the
// buttons, and never has to hand them over. When the computer sleeps, the whole program does, without being asked.

// Takes the screens over from the HOME Menu when the game starts.
GAME_FUNCTION(0x00124784, void, (void*)) {
}

GAME_FUNCTION(0x001302EC, int, (unsigned int)) {
    return kSuccess;
}

// Begin and end a request.
GAME_FUNCTION(0x0013F6F4, void, ()) {
}

GAME_FUNCTION(0x0013F74C, void, ()) {
}

// Several small requests in one, by number.
GAME_FUNCTION(0x0013F59C, int, (int, const void*, unsigned int, void* answer, unsigned int size, int* result)) {
    if (answer) {
        std::memset(answer, 0, size);
    }
    if (result) {
        *result = kSuccess;
    }
    return kSuccess;
}

// Two of them: a change from one program to another may go on, and the 3DS may sleep if it is closed.
GAME_FUNCTION(0x0012FC2C, void, (unsigned int)) {
}

GAME_FUNCTION(0x0012FE90, void, ()) {
}

// Whether the HOME Menu waits for the screens, and whether the program is an application or one of the system's.
GAME_FUNCTION(0x00123D14, bool, ()) {
    return false;
}

GAME_FUNCTION(0x0013F3FC, bool, ()) {
    return true;
}

GAME_FUNCTION(0x00154270, bool, ()) {
    return false;
}

// Both open the HOME Menu, and return whether they did: the first when its button was pressed, the second when the
// system wants the screens back.
GAME_FUNCTION(0x00123794, bool, ()) {
    return false;
}

GAME_FUNCTION(0x001245E8, bool, ()) {
    return false;
}

// Waits until the game has the screens again, and gives the message that came with them.
GAME_FUNCTION(0x00124090, int, (unsigned int* sender, void*, unsigned int, unsigned int* size, unsigned int* handle,
                                long long)) {
    for (unsigned int* const result : {sender, size, handle}) {
        if (result) {
            *result = 0;
        }
    }
    return kSuccess;
}

// Answers the system's question whether the 3DS may sleep.
GAME_FUNCTION(0x0012F814, void, (int)) {
}

// Opens the connection to the HOME Menu, and starts the thread that waits for messages from the system.
GAME_FUNCTION(0x001043D4, int, (unsigned int)) {
    return kSuccess;
}

GAME_FUNCTION(0x001087B8, int, ()) {
    return kSuccess;
}

// Three bits of a value that the connection to the HOME Menu sets.
GAME_FUNCTION(0x0012F7F0, int, ()) {
    return 0;
}

// Sends a message to another program.
GAME_FUNCTION(0x001547E0, int, (unsigned int, unsigned int, const void*, unsigned int, unsigned int, long long)) {
    return kSuccess;
}

// The programs of the system that a game can open over itself: the keyboard, and the one that sets a Circle Pad Pro up.
// There are none, so one that the game starts ends at once and leaves what the game gave it as it was. The game takes
// that for a keyboard that was closed without a name.

GAME_FUNCTION(0x001549D4, int, (unsigned int, bool* isRunning)) {
    *isRunning = false;
    return kSuccess;
}

GAME_FUNCTION(0x005D07FC, int, (unsigned int)) {
    return kSuccess;
}

GAME_FUNCTION(0x005D0B24, int, (unsigned int)) {
    return kSuccess;
}

GAME_FUNCTION(0x005D0698, int, (unsigned int, void*, unsigned int, unsigned int)) {
    return kSuccess;
}

GAME_FUNCTION(0x00115420, int, (bool)) {
    return kSuccess;
}

// Memory

// What the C++ library takes for `new` and gives back. On the 3DS a program's memory holds zeros until it is used, and
// code can rely on that without saying so.
GAME_FUNCTION(0x002FF594, void*, (unsigned int size)) {
    return std::calloc(1, std::max(size, 1u));
}

GAME_FUNCTION(0x00300238, void, (void* block)) {
    std::free(block);
}

// Reserves a range of the 3DS's addresses, for a thread's stack for example. The system does that here.
GAME_FUNCTION(0x00162278, bool, (void*, unsigned int)) {
    return true;
}

// Both make files load as slowly as they do from a card, on the 3DS developers have.
GAME_FUNCTION(0x00107E78, void, ()) {
}

GAME_FUNCTION(0x0012D64C, void, (bool)) {
}

// Shares memory with another program, and ends that. The game has two copies of the second.
GAME_FUNCTION(0x001D8804, int, (unsigned int* block, void*, unsigned int, unsigned int, unsigned int)) {
    *block = 0;
    return kSuccess;
}

GAME_FUNCTION(0x0012DA54, void, (void*)) {
}

GAME_FUNCTION(0x001C1254, void, (void*)) {
}

// What the code before the game's main function asks for, which the port does not run: how much memory the program has
// taken, more of it for graphics and for the game, the range of addresses around one, an object for a block of memory,
// the C++ library's heap, and a place to find the main thread's own memory again.
GAME_FUNCTION(0x0010590C, int, ()) {
    return 0;
}

GAME_FUNCTION(0x00105960, int, (unsigned int)) {
    return kSuccess;
}

GAME_FUNCTION(0x00105A40, void, (unsigned int)) {
}

GAME_FUNCTION(0x0010FDF8, int, (unsigned int* range, unsigned int* page, unsigned int)) {
    std::fill_n(range, 4, 0u); // where it starts, its size, what may be done with it, and what it is
    *page = 0;
    return kSuccess;
}

GAME_FUNCTION(0x0010F5D0, void, (void*, unsigned int)) {
}

GAME_FUNCTION(0x0010894C, void, (void*, unsigned int)) {
}

GAME_FUNCTION(0x00108314, void, ()) {
}

// Threads' own memory. The system prepares it here: the 16 places a thread has for the game, and what the C++ library
// keeps of the exceptions of each thread, which the last function finds.
GAME_FUNCTION(0x00121904, void, ()) {
}

GAME_FUNCTION(0x00121950, void, ()) {
}

GAME_FUNCTION(0x0015AF6C, void**, ()) {
    static thread_local void* exceptions = nullptr;
    return &exceptions;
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

// Prepares the 3DS for locks.
GAME_FUNCTION(0x001081D4, void, ()) {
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

// Buttons, touch and motion. The library has one of each, so the reader the game passes says nothing. The program opens
// them before the game starts.

// The devices' part of the game's memory gets their events and the addresses of what they measure. The game's code only
// uses one of them: before it reads the gyroscope for the first time it waits for its event.
GAME_FUNCTION(0x00108328, int, (void* devices, const char*)) {
    constexpr int kGyroscope = 7;
    const Imamura::Handle event = Imamura::NewEvent(true);
    Imamura::SignalEvent(event);
    static_cast<unsigned int*>(devices)[kGyroscope] = event;
    return kSuccess;
}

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

// Makes the reader, in memory the game has for it.
GAME_FUNCTION(0x00108518, void*, (void* reader, void*, void*)) {
    Imamura::ResetMotion();
    return reader;
}

GAME_FUNCTION(0x00114870, void, (void*)) {
    Imamura::ResetMotion();
}

// How strongly the zero drift works: 0, 1 or 2. The game only asks for 1, which is what the library does.
GAME_FUNCTION(0x00114618, void, (void*, const unsigned char*)) {
}

GAME_FUNCTION(0x00108500, void, (void*)) {
    Imamura::SetMotionZeroPlay(true);
}

GAME_FUNCTION(0x0010850C, void, (void*)) {
    Imamura::SetMotionZeroDrift(true);
}

// Turns the accelerometer on.
GAME_FUNCTION(0x00122A84, int, ()) {
    return kSuccess;
}

// The Circle Pad Pro, which is not there.

GAME_FUNCTION(0x00161FA4, int, ()) {
    return kNoInfrared;
}

GAME_FUNCTION(0x0013C47C, int, ()) {
    return kNoInfrared;
}

GAME_FUNCTION(0x0013C4BC, int, ()) {
    return kNoInfrared;
}

GAME_FUNCTION(0x001CABE4, int, ()) {
    return kNoInfrared;
}

// Opens the connection. The game gives up when that fails, so it does not get to the ones below.
GAME_FUNCTION(0x001D536C, int, (void*, unsigned int, unsigned int, unsigned int, unsigned int, unsigned int, int)) {
    return kNoInfrared;
}

// Looks for one, and sends, receives and lets go of what was received.
GAME_FUNCTION(0x001D5A00, int, (unsigned int)) {
    return kNoInfrared;
}

GAME_FUNCTION(0x001D5D44, int, (const void*, int)) {
    return kNoInfrared;
}

GAME_FUNCTION(0x001D5E64, int, (void*, unsigned int, unsigned int* size, int* left, bool)) {
    *size = 0;
    *left = 0;
    return kNoInfrared;
}

GAME_FUNCTION(0x001D016C, int, ()) {
    return kNoInfrared;
}

// How the connection is: 0 for none.
GAME_FUNCTION(0x001D5CA8, unsigned char, ()) {
    return 0;
}

// Give the events for something sent, something received and a change of the connection.
GAME_FUNCTION(0x001CFD04, void, (unsigned int*)) {
}

GAME_FUNCTION(0x001D55AC, void, (unsigned int*)) {
}

GAME_FUNCTION(0x001D5D00, void, (unsigned int*)) {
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
    return Bindings::Unmount(Bindings::GetPlace(name));
}

// Save data. The game mounts it as "data:" for each job of its thread for files, and unmounts it after that.

GAME_FUNCTION(0x0012D1F0, int, (const char* name)) {
    return Bindings::MountSave(Bindings::GetPlace(name));
}

// The numbers of files and folders do not matter: libimamura's save data has room for more than the game's three files.
GAME_FUNCTION(0x001514D0, int, (unsigned int, unsigned int, bool)) {
    return Bindings::FormatSave();
}

GAME_FUNCTION(0x0013C120, int, (const char* name)) {
    return Bindings::Commit(Bindings::GetPlace(name));
}

GAME_FUNCTION(0x005C6690, int, (const char16_t* path)) {
    Bindings::GameArchive* archive = Bindings::GetArchive(Bindings::GetPlace(path));
    if (!archive) {
        return Bindings::kNoSuchPlace;
    }
    while (*path++ != ':') {
    }
    const auto size = static_cast<unsigned int>((std::char_traits<char16_t>::length(path) + 1) * sizeof(char16_t));
    const Bindings::GamePath name = {4, path, size};
    return archive->DeleteFile(&name);
}

// Sets the size, and where the next bytes go is at most there.
GAME_FUNCTION(0x005C6EA0, int, (GameOpenFile* file, long long size)) {
    Bindings::GameFile* object = GetFile(*file);
    const int result = object ? object->SetSize(size) : Bindings::kNoFile;
    if (result >= 0) {
        file->sizeLow = static_cast<unsigned int>(size);
        file->sizeHigh = static_cast<int>(size >> 32);
        SetPosition(*file, std::min(GetPosition(*file), size));
    }
    return result;
}

GAME_FUNCTION(0x005C6EE8, int, (GameOpenFile* file, int* written, const void* buffer, unsigned int size, bool flush)) {
    *written = 0;
    if (size == 0) {
        return kSuccess;
    }
    // The game stops when it closes a file in which something was not flushed.
    file->object = (file->object | GameOpenFile::kNotFlushed) - (flush ? 1 : 0);
    Bindings::GameFile* object = GetFile(*file);
    const int result = object ? object->Write(written, GetPosition(*file), buffer, size, flush) : Bindings::kNoFile;
    SetPosition(*file, GetPosition(*file) + *written);
    return result;
}

// The keyboard. The game sets the fields of the record itself, and takes the text when the result is 2.

GAME_FUNCTION(0x005D0004, void, (Imamura::SwkbdState* state)) {
    Imamura::ClearKeyboard(state);
}

// The memory for the answer. The 3DS's keyboard can also learn words, for which the panel needs none.
GAME_FUNCTION(0x005D00E0, unsigned int, (const Imamura::SwkbdState* state, bool, bool)) {
    return Imamura::GetKeyboardMemorySize(*state);
}

// Shows it and returns when the player is done. The game gives the text to start with, and nothing for what it could
// give besides: words, what the keyboard has learnt, and a function that looks at the answer. The first argument gets
// why the program goes on, for which 0 is the usual reason.
GAME_FUNCTION(0x005D017C, bool,
              (unsigned char* reason, Imamura::SwkbdState* state, void* memory, unsigned int size,
               const unsigned short* text, const void*, const void*, const void*, const void*)) {
    *reason = 0;
    return Imamura::ShowKeyboard(state, memory, size, text);
}

// Sound. The game starts it, and Nintendo's library above the voices does the rest.

GAME_FUNCTION(0x0013C860, int, ()) {
    return kSuccess;
}

GAME_FUNCTION(0x0013C92C, void, ()) {
}

GAME_FUNCTION(0x0013D340, void, ()) {
    Imamura::StartVoices();
}

// 0 is mono, 1 stereo and 2 surround, as in the library.
GAME_FUNCTION(0x00151F5C, bool, (int output)) {
    Imamura::SetSoundOutput(static_cast<Imamura::SoundOutput>(output));
    return true;
}

GAME_FUNCTION(0x001CBAFC, void, (int bus, float volume)) {
    Imamura::SetBusVolume(bus, volume);
}
