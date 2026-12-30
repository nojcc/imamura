// The functions of Nintendo's graphics library that the game calls. They keep what the library keeps, as far as the
// game sees it, and leave the drawing to libimamura. Each does what the function at its address does.
//
// The state is under the names mm3d-decomp has for it, because the game's code uses some of it, too. A case the game
// never asks for stops the program with a report.
//
// These take the place of run_command_list.cpp and of FUN_00148a14 in src/sdk/ of mm3d-decomp.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>

#include "bindings/game_types.h"
#include "imamura/commands.h"
#include "imamura/graphics.h"
#include "imamura/memory.h"
#include "imamura/os.h"

#include "game_names.inc"

#define GAME_FUNCTION(address, result, parameters) extern "C" result GAME_NAME_##address parameters
// One of the game's own that is called here
#define GAME_CODE(address, result, parameters) extern "C" result GAME_NAME_##address parameters

GAME_CODE(0x0013F384, int, ()); // whether the game gives up a part of the video memory

GameGraphics gNngxState;
extern GameAllocate D_006A3DB0; // graphics_allocator.cpp has both
extern GameRelease D_006A3DB4;
// Where the next command goes, and the end of the memory for commands. The 3DS's addresses, both 0 without any
extern "C" {
unsigned int D_006A3A88;
unsigned int D_006A3A8C;
// The library's start (0x11B184) fails when this is not 0. No function of the game sets it, only 0x1366B4 clears it.
unsigned int D_006A3A90;
}
static GameBuffers buffers;

namespace {

// OpenGL's and the library's numbers for what the game asks for
enum : unsigned int {
    kHeap = 0x10000, // memory of the game that is not video memory
    kVideoMemoryA = 0x20000,
    kVideoMemoryB = 0x30000,

    kTopScreen = 0x400,
    kTopScreenRight = 0x401, // for the right eye
    kTouchScreen = 0x410,
    kScreenAddress = 0x600,

    kUsedBytes = 0x202,
    kListName = 0x207,
    kNextCommand = 0x208,
    kReady = 0x300, // a list that runs when it is asked to
    kForCommands = 0x105,

    kVertices = 0x8892,
    kIndices = 0x8893,
    kForBuffers = 0x102,
    kDrawnOften = 0x88E4,
    kBufferAddress = 0x6791,
    // Where a buffer goes: the part of the memory, and whether the processor can write to it there
    kInHeap = 0x01000000 | kHeap,
    kInVideoMemoryA = 0x02000000 | kVideoMemoryA,
    kInVideoMemoryB = 0x02000000 | kVideoMemoryB,

    kTestDepth = 0x0B71,
    kCullFaces = 0x0B44,
    kIfLess = 0x0201,
    kCounterclockwise = 0x0901,
    kBackFaces = 0x0405,
};

enum RequestKind : unsigned char { kCopyMemory = 0, kRunCommands = 1, kCopyRows = 4 };
const int kRowStep = 16; // what a request of kCopyRows counts widths and gaps in
// In the third value of kRunCommands. The first says that the processor's cache is not in the way.
const unsigned int kIsFlushed = 4;
const unsigned int kIsForeign = 2;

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

// The opposite
unsigned int GetChipAddress(unsigned int address) {
    return address >= 0x1F000000 ? address - 0x7000000 : address + 0xC000000;
}

// What the game has turned on. Both are off at the start (0x127C7C).
bool isDepthTested;
bool areFacesCulled;

// Names that are taken stay taken. The library starts with 1 (0x11B184).
std::map<unsigned int, GameScreenBuffer> screenBuffers;
unsigned int nextScreenBuffer = 1;
std::map<unsigned int, GameCommandList> commandLists;
unsigned int nextCommandList = 1;
struct Buffer {
    GameBufferName name = {};
    GameBuffer buffer = {};
};
std::map<unsigned int, Buffer> allBuffers;
unsigned int nextBuffer = 1;

template <typename Taken>
unsigned int TakeName(const Taken& taken, unsigned int& next) {
    while (taken.contains(next)) {
        next++;
    }
    return next++;
}

GameCommandList& GetCommandList(unsigned int name) {
    GameCommandList& list = commandLists[name];
    if (list.name == 0) {
        list.name = name;
        list.state = kReady;
    }
    return list;
}

// Null when the list that commands go to has no memory for them, or there is no such list.
GameCommandList* GetBoundList() {
    GameCommandList* list = gNngxState.boundList;
    if (!list || list->buffer == 0) {
        Imamura::StopWithReport("The game used a command list that it had not made.");
        return nullptr;
    }
    list->used = D_006A3A88 - list->buffer;
    return list;
}

// To be filled in by the caller. All that no one has set are zero.
GameCommandRequest& AddRequest(GameCommandList& list, RequestKind kind) {
    if (list.requestCount >= static_cast<int>(list.requestCapacity)) {
        Imamura::StopWithReport("The game asked for more in one command list than it has room for.");
    }
    GameCommandRequest& request = list.requests[list.requestCount];
    request.kind = kind;
    return request;
}

void RunRequest(const GameCommandRequest& request) {
    const unsigned int* values = request.values;
    bool isDone = false;
    switch (request.kind) {
        case kCopyMemory:
            isDone = Imamura::CopyGraphicsMemory(GetChipAddress(values[0]), GetChipAddress(values[1]), values[2]);
            break;
        case kRunCommands:
            isDone = Imamura::RunCommandList(GetChipAddress(values[0]), values[1]);
            break;
        case kCopyRows:
            isDone = Imamura::CopyPictureRows(GetChipAddress(values[0]), GetChipAddress(values[1]),
                                              (values[3] >> 16) * kRowStep, (values[3] & 0xFFFF) * kRowStep, values[2]);
            break;
    }
    if (!isDone) {
        Imamura::StopWithReport("Something the game asked of the graphics chip could not be done.");
    }
}

// The 3DS's chip does one after the other while the game goes on. Here the game goes on when all are done.
void RunRequests(GameCommandList& list) {
    while (list.requestsDone < list.requestCount) {
        RunRequest(list.requests[list.requestsDone]);
        list.requestsStarted++;
        list.requestsDone++;
    }
}

void FinishRequest(GameCommandList& list) {
    list.requestCount++;
    if (gNngxState.runningList == &list && gNngxState.isStarted) {
        RunRequests(list);
    }
}

// Ends the commands since the last request and makes a request of them.
void EndCommands(GameCommandList& list, unsigned int flag) {
    // A list for the chip has a multiple of 16 bytes. The first of these only fills it up: it writes the highest byte
    // of a register, which means nothing.
    const unsigned int kCommands[][2] = {
        {0, 0x80000 | Imamura::kTriangles},
        {1, 0xF0000 | Imamura::kPictureFlush},
        {1, 0xF0000 | Imamura::kPictureForget},
        {0x12345678, 0xF0000 | Imamura::kListEnd},
    };
    const unsigned int skipped = list.used & 8 ? 1 : 0;
    const unsigned int size = sizeof(kCommands) - skipped * sizeof(kCommands[0]);
    const bool isEnough = D_006A3A88 <= D_006A3A8C && D_006A3A8C - D_006A3A88 >= size;
    void* end = isEnough ? Imamura::GetGraphicsMemory(GetChipAddress(D_006A3A88), size) : nullptr;
    if (!end) {
        Imamura::StopWithReport("A command list of the game is full.");
        return;
    }
    std::memcpy(end, kCommands[skipped], size);
    D_006A3A88 += size;
    list.used += size;

    GameCommandRequest& request = AddRequest(list, kRunCommands);
    request.values[0] = list.buffer + list.start;
    request.values[1] = list.used - list.start;
    request.values[2] = (request.values[2] & ~kIsForeign) | flag;
    list.start = list.used;
    FinishRequest(list);
}

void AddCommand(unsigned int value, unsigned int header) {
    if (!GetBoundList()) {
        return;
    }
    const unsigned int command[] = {value, header};
    const bool isEnough = D_006A3A88 < D_006A3A8C && D_006A3A8C - D_006A3A88 >= sizeof(command);
    void* place = isEnough ? Imamura::GetGraphicsMemory(GetChipAddress(D_006A3A88), sizeof(command)) : nullptr;
    if (!place) {
        Imamura::StopWithReport("A command list of the game is full.");
        return;
    }
    std::memcpy(place, command, sizeof(command));
    D_006A3A88 += sizeof(command);
}

void ClearRequests(GameCommandList& list) {
    list.used = 0;
    list.unknown10 = 0;
    list.requestCount = 0;
    list.requestsStarted = 0;
    list.requestsDone = 0;
}

// Null for anything the game doesn't have two of
GameBufferName** GetBufferPlace(unsigned int target) {
    return target == kVertices ? &buffers.vertices : target == kIndices ? &buffers.indices : nullptr;
}

GameBuffer* GetBoundBuffer(const char* function, unsigned int target) {
    GameBufferName** place = GetBufferPlace(target);
    if (!place || !*place) {
        Refuse(function, target);
        return nullptr;
    }
    return (*place)->buffer;
}

// The processor writes to the heap itself. The chip copies to the video memory, after what the list asks for so far.
void WriteBuffer(const GameBuffer& buffer, unsigned int offset, const void* data, unsigned int size) {
    if (buffer.location == kInHeap) {
        std::memcpy(static_cast<char*>(buffer.memory) + offset, data, size);
        Imamura::FlushGraphicsMemory(GetChipAddress(buffer.address + offset), size);
    } else if (GameCommandList* list = GetBoundList()) {
        GameCommandRequest& request = AddRequest(*list, kCopyMemory);
        request.values[0] = GetGameAddress(data);
        request.values[1] = buffer.address + offset;
        request.values[2] = size;
        FinishRequest(*list);
    }
}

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
        names[i] = TakeName(screenBuffers, nextScreenBuffer);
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

// Command lists

GAME_FUNCTION(0x0011B050, void, (int count, unsigned int* names)) {
    for (int i = 0; i < count; i++) {
        names[i] = TakeName(commandLists, nextCommandList);
        GetCommandList(names[i]);
    }
}

GAME_FUNCTION(0x001369F4, void, (unsigned int name)) {
    if (GameCommandList* last = gNngxState.boundList) {
        last->used = D_006A3A88 - last->buffer;
    }
    GameCommandList* list = name != 0 ? &GetCommandList(name) : nullptr;
    gNngxState.boundList = list;
    const bool hasMemory = list && list->buffer != 0;
    D_006A3A88 = hasMemory ? list->buffer + list->used : 0;
    D_006A3A8C = hasMemory ? list->buffer + list->size : 0;
}

GAME_FUNCTION(0x0011AE00, void, (int size, int requestCount)) {
    GameCommandList* list = gNngxState.boundList;
    if (!list) {
        return;
    }
    if (list->buffer != 0) {
        D_006A3DB4(kHeap, kForCommands, list->name,
                   Imamura::GetGraphicsMemory(GetChipAddress(list->buffer), list->size));
    }
    const unsigned int requestSize = static_cast<unsigned int>(requestCount * sizeof(GameCommandRequest));
    void* memory = D_006A3DB0(kHeap, kForCommands, list->name, size + requestSize);
    if (!memory) {
        Imamura::StopWithReport("There is no memory for a command list of the game.");
        return;
    }
    list->buffer = GetGameAddress(memory);
    list->size = static_cast<unsigned int>(size);
    list->requests = reinterpret_cast<GameCommandRequest*>(static_cast<char*>(memory) + size);
    list->requestCapacity = static_cast<unsigned int>(requestCount);
    std::memset(list->requests, 0, requestSize);
    ClearRequests(*list);
    D_006A3A88 = list->buffer;
    D_006A3A8C = list->buffer + list->size;
}

GAME_FUNCTION(0x00136B5C, void, ()) {
    GameCommandList* list = gNngxState.boundList;
    if (!list || list->buffer == 0) {
        return;
    }
    std::memset(list->requests, 0, list->requestCount * sizeof(GameCommandRequest));
    ClearRequests(*list);
    list->start = 0;
    D_006A3A88 = list->buffer;
    D_006A3A8C = list->buffer + list->size;
}

GAME_FUNCTION(0x00136C28, void, (unsigned int what, unsigned int* value)) {
    switch (what) {
        case kUsedBytes:
            if (const GameCommandList* list = GetBoundList()) {
                *value = list->used;
            }
            break;
        case kListName:
            *value = gNngxState.boundList ? gNngxState.boundList->name : 0;
            break;
        case kNextCommand:
            *value = D_006A3A88;
            break;
        default:
            Refuse("0x136C28", what);
    }
}

GAME_FUNCTION(0x001486E4, void, ()) {
    if (GameCommandList* list = GetBoundList()) {
        EndCommands(*list, 0);
    }
}

// The same, unless there is nothing to end
GAME_FUNCTION(0x0012961C, void, ()) {
    GameCommandList* list = GetBoundList();
    if (list && list->used != list->start) {
        EndCommands(*list, kIsFlushed);
    }
}

// Runs commands that are somewhere else after those of the list so far.
GAME_FUNCTION(0x001367AC, void, (const unsigned int* commands, int size)) {
    GameCommandList* list = GetBoundList();
    if (!list) {
        return;
    }
    if (list->used != list->start) {
        EndCommands(*list, 0);
    }
    GameCommandRequest& request = AddRequest(*list, kRunCommands);
    // The game has the address as a number and only makes a pointer of it for this call.
    request.values[0] = static_cast<unsigned int>(reinterpret_cast<std::uintptr_t>(commands));
    request.values[1] = static_cast<unsigned int>(size);
    request.values[2] |= kIsFlushed | kIsForeign;
    FinishRequest(*list);
}

// Copies the start of every row of a picture. The two sides have a width and a gap each, which the game always gives
// the same (0x1107F8, 0x11E50C).
GAME_FUNCTION(0x001368B4, void,
              (const void* from, int width, int gap, void* to, int toWidth, int toGap, unsigned int size)) {
    if (width != toWidth || gap != toGap || (width | gap) % kRowStep != 0) {
        Imamura::StopWithReport("The game asked for a copy of rows that it is not known to need.");
        return;
    }
    GameCommandList* list = GetBoundList();
    if (!list) {
        return;
    }
    GameCommandRequest& request = AddRequest(*list, kCopyRows);
    const unsigned int row = static_cast<unsigned int>((width / kRowStep) << 16 | gap / kRowStep);
    request.values[0] = GetGameAddress(from);
    request.values[1] = GetGameAddress(to);
    request.values[2] = size;
    request.values[3] = row;
    request.values[4] = row;
    FinishRequest(*list);
}

// Runs the list. What is added to it later runs at once, until another one is run.
GAME_FUNCTION(0x0015BAB8, void, ()) {
    GameCommandList* list = gNngxState.boundList;
    if (!list) {
        return;
    }
    if (list->state != kReady) {
        Refuse("0x15BAB8", list->state);
        return;
    }
    gNngxState.runningList = list;
    gNngxState.isStarted = true;
    RunRequests(*list);
}

// Waits for the list that runs, which has always run by then.
GAME_FUNCTION(0x00148A14, void, ()) {
}

// Buffers of vertices and indices

GAME_FUNCTION(0x00147FC8, void, (int count, unsigned int* names)) {
    for (int i = 0; i < count; i++) {
        names[i] = TakeName(allBuffers, nextBuffer);
        Buffer& buffer = allBuffers[names[i]];
        buffer.name = {names[i], 0, &buffer.buffer};
    }
}

GAME_FUNCTION(0x0016AF44, void, (unsigned int target, unsigned int name)) {
    GameBufferName** place = GetBufferPlace(target);
    const auto buffer = allBuffers.find(name);
    if (!place || buffer == allBuffers.end()) {
        Refuse("0x16AF44", place ? name : target);
        return;
    }
    *place = &buffer->second.name;
}

// Gives the buffer memory, and fills it when there is something to fill it with. The game does this once for each. It
// adds the place to the target, and nothing or kInHeap for the heap (0x105F54, 0x5E1574, 0x5E15A0, 0x5E15CC, 0x6020CC).
GAME_FUNCTION(0x00147750, void, (unsigned int target, unsigned int size, const void* data, unsigned int usage)) {
    GameBuffer* buffer = GetBoundBuffer("0x147750", target & 0xFFFF);
    if (!buffer || size == 0) {
        return;
    }
    const unsigned int location = target >> 16 != 0 ? target & 0xFFFF0000 : kInHeap;
    if (location != kInHeap && location != kInVideoMemoryA && location != kInVideoMemoryB) {
        Refuse("0x147750", location);
        return;
    }
    if (usage != kDrawnOften) {
        Refuse("0x147750", usage);
        return;
    }
    if (buffer->memory) {
        Imamura::StopWithReport("The game gave a buffer new memory, which it is not known to do.");
        return;
    }
    const unsigned int name = (*GetBufferPlace(target & 0xFFFF))->name;
    buffer->memory = D_006A3DB0(location & 0xFF0000, kForBuffers, name, size);
    if (!buffer->memory) {
        Imamura::StopWithReport("There is no memory for a buffer of the game.");
        return;
    }
    buffer->address = GetGameAddress(buffer->memory);
    buffer->size = size;
    buffer->location = location;
    if (data) {
        WriteBuffer(*buffer, 0, data, size);
    }
}

// The game only asks for the address (0x132814, 0x140C08).
GAME_FUNCTION(0x00148234, void, (unsigned int target, unsigned int what, int* value)) {
    if (what != kBufferAddress) {
        Refuse("0x148234", what);
        return;
    }
    if (const GameBuffer* buffer = GetBoundBuffer("0x148234", target)) {
        *value = static_cast<int>(buffer->address);
    }
}

// Replaces a part of what is in the buffer.
GAME_FUNCTION(0x001BDE88, void, (unsigned int target, unsigned int offset, int size, const void* data)) {
    const GameBuffer* buffer = GetBoundBuffer("0x1BDE88", target);
    if (!buffer || size == 0) {
        return;
    }
    if (size < 0 || offset > buffer->size || static_cast<unsigned int>(size) > buffer->size - offset) {
        Imamura::StopWithReport("The game wrote behind the end of a buffer.");
        return;
    }
    WriteBuffer(*buffer, offset, data, static_cast<unsigned int>(size));
}

// Names that are 0 or not taken are left out.
GAME_FUNCTION(0x0015B4C4, void, (int count, const unsigned int* names)) {
    for (int i = 0; i < count; i++) {
        const auto entry = allBuffers.find(names[i]);
        if (entry == allBuffers.end()) {
            continue;
        }
        for (GameBufferName** place : {&buffers.vertices, &buffers.indices}) {
            if (*place == &entry->second.name) {
                *place = nullptr;
            }
        }
        const GameBuffer& buffer = entry->second.buffer;
        if (buffer.memory) {
            D_006A3DB4(buffer.location & 0xFF0000, kForBuffers, names[i], buffer.memory);
        }
        nextBuffer = std::min(nextBuffer, names[i]);
        allBuffers.erase(entry);
    }
}

// What is drawn (0x105F08)

GAME_FUNCTION(0x001175E8, void, (unsigned int what)) {
    switch (what) {
        case kTestDepth:
            if (!isDepthTested) {
                // On, if less, and everything is written, which is what the library starts with (0x136548). Only the
                // first byte goes to the register.
                AddCommand(0x1F41, 0x10000 | Imamura::kDepthTest);
                isDepthTested = true;
            }
            break;
        case kCullFaces:
            if (!areFacesCulled) {
                AddCommand(2, 0xF0000 | Imamura::kCulling); // the back, where the front is counterclockwise
                areFacesCulled = true;
            }
            break;
        default:
            Refuse("0x1175E8", what);
    }
}

// The library starts with the only value that the game gives each of these (0x127C7C), so there is nothing to change.

GAME_FUNCTION(0x0010EEA0, void, (unsigned int condition)) {
    if (condition != kIfLess) {
        Refuse("0x10EEA0", condition);
    }
}

GAME_FUNCTION(0x0010F000, void, (unsigned int front)) {
    if (front != kCounterclockwise) {
        Refuse("0x10F000", front);
    }
}

GAME_FUNCTION(0x0010EDD8, void, (unsigned int faces)) {
    if (faces != kBackFaces) {
        Refuse("0x10EDD8", faces);
    }
}
