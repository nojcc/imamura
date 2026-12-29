// Runs the game's matched code that uses Nintendo's graphics library against the port's functions for it. Where no
// matched code makes a call, or it needs code without a match, the test makes the same call itself.
#include "global.h"
#include "grezzo/class_0063ba7c.h"
#include "grezzo/unk_12522c.h"

#include "graphics_drawing.h"
#include "host.h"
#include "imamura/memory.h"

using namespace Imamura;

extern "C" {
void FUN_0011add0(u32 screen);
void FUN_00114fdc(void);
void FUN_001486cc(u32 amount);
void Graph_RunBoundCmdlist(Unk131970* lists);
extern u32 D_006A3A8C;
void FUN_00129264(Unk1254B0* self, u32 screen);
}

namespace {

// The memory the game's allocators would give, one block after another, and what was asked of them last
struct Request {
    u32 place;
    u32 kind;
    u32 name;
    u32 size;
};
Request sLastRequest;
void* sLastReleased;
u32 sMainUsed;
u32 sVideoUsed;

void* Allocate(u32 place, u32 kind, u32 name, u32 size) {
    const Request request = {place, kind, name, size};
    sLastRequest = request;
    const bool isMain = place == 0x10000;
    u32& used = isMain ? sMainUsed : sVideoUsed;
    void* memory = GetGraphicsMemory((isMain ? kMainMemory : kVideoMemory) + used, size);
    CHECK(memory);
    used += (size + 0x7F) & ~0x7Fu;
    return memory;
}

void Release(u32, u32, u32, void* memory) {
    sLastReleased = memory;
}

// Leaves the state as 0x11B184 does, the library's start, which mm3d-decomp has not matched: all of it is zero but for
// the sizes of the screens and the mode. It also keeps the two functions the game gives it for memory. The command list
// it makes for itself is gone again at the end, with nothing bound and nothing running.
void Start() {
    u32* sizes = reinterpret_cast<u32*>(&gNngxState);
    sizes[0] = 240;
    sizes[1] = 240;
    sizes[2] = 400;
    sizes[3] = 320;
    gNngxState.mode = 0x700;
    D_006A3DB0.alloc = Allocate;
    D_006A3DB0.free = Release;
}

// A list to write to, made the way 0x11B184 makes its own: name 1, 0x10000 bytes and 16 requests
void StartWithList() {
    Start();
    nngxBindCmdlist(1);
    FUN_0011ae00(0x10000, 16);
}

// The memory at an address the game keeps, by way of the game's own code for the chip's address
u32* At(u32 address) {
    u32* memory = static_cast<u32*>(GetGraphicsMemory(FUN_0013ef14(address), 4));
    CHECK(memory);
    return memory;
}

u32 Get(u32 what) {
    u32 value = 0xDEADBEEF;
    FUN_00136c28(what, &value);
    return value;
}

// Writes a command the way the game does: to where the next one goes, and then says how much it wrote.
void Write(u32 id, u32 value) {
    u32* command = At(D_006A3A88);
    command[0] = value;
    command[1] = PICA_COMMAND_ALL_BYTES | id;
    FUN_001486cc(8);
}

// The commands the library ends a list with (0x1486E4)
void CheckEnd(const u32* end) {
    CHECK(end[0] == 1 && end[1] == 0xF0111 && end[2] == 1 && end[3] == 0xF0110);
    CHECK(end[4] == 0x12345678 && end[5] == 0xF0010);
}

// The game's 0x110F94 asks these four things and gives the answers to its two heaps. 0x114FDC keeps a part back.
void TestVideoMemory() {
    char* start = static_cast<char*>(GetGraphicsMemory(kVideoMemory, 1));
    CHECK(FUN_0014867c(0x20000) == start && FUN_001299a4(0x20000) == 0x300000);
    CHECK(FUN_0014867c(0x30000) == start + 0x300000 && FUN_001299a4(0x30000) == 0x300000);
    FUN_00114fdc();
    CHECK(FUN_0014867c(0x20000) == start + 0x180000 && FUN_001299a4(0x20000) == 0x180000);
    CHECK(FUN_0014867c(0x30000) == start + 0x380000 && FUN_001299a4(0x30000) == 0x280000);
}

// With the formats, sizes and place that 0x108CCC gives for the three screens
void TestScreens() {
    Start();
    Unk1254B0 screens[3] = {};
    for (int i = 0; i < 3; i++) {
        Unk1254B0& screen = screens[i];
        const s32 height = i == 2 ? 320 : 400;
        FUN_00115d58(&screen, 0x8051, 240, height, 0x10000);
        CHECK(screen.initialized && screen.names[0] == 2 * i + 1u && screen.names[1] == 2 * i + 2u);
        CHECK(sLastRequest.place == 0x10000 && sLastRequest.kind == 0x104 && sLastRequest.name == screen.names[1]);
        CHECK(sLastRequest.size == 240u * height * 3);
        // The game's own code makes the chip's addresses of these two.
        CHECK(FUN_0013ef14(screen.addresses[1]) == kMainMemory + sMainUsed - ((sLastRequest.size + 0x7F) & ~0x7Fu));
        CHECK(screen.addresses[1] - screen.addresses[0] == ((sLastRequest.size + 0x7F) & ~0x7Fu));
        CHECK(!gNngxState.unk_128[0]);
    }
    CHECK(!sLastReleased);

    const u32 numbers[] = {0x400, 0x401, 0x410};
    for (int i = 0; i < 3; i++) {
        screens[i].index = 1;
        FUN_00129264(&screens[i], numbers[i]);
        CHECK(gNngxState.unk_124 == i && gNngxState.unk_128[i]->name == screens[i].names[1]);
        CHECK(gNngxState.unk_128[i]->width == 240 && gNngxState.unk_128[i]->height == (i == 2 ? 320 : 400));
        CHECK(gNngxState.unk_128[i]->format == 0x8051 && gNngxState.unk_128[i]->location == 0x10000);
    }
    // In video memory, and in place of the one it had
    void* old = gNngxState.unk_128[2]->data;
    FUN_00129390(0x8051, 240, 320, 0x20000);
    u32 address;
    FUN_00129910(0x600, &address);
    CHECK(sLastReleased == old && FUN_0013ef14(address) == kVideoMemory);
}

void TestNames() {
    Start();
    FUN_00129288(2);
    NngxDisplayBuffer* second = gNngxState.unk_128[0];
    CHECK(second && second->name == 2 && !second->data);
    u32 names[3];
    FUN_001297d8(3, names);
    CHECK(names[0] == 1 && names[1] == 3 && names[2] == 4);
    FUN_001297d8(0, names);
    FUN_001297d8(1, names);
    CHECK(names[0] == 5);
    FUN_00129288(0);
    CHECK(!gNngxState.unk_128[0]);
    FUN_00129288(2);
    CHECK(gNngxState.unk_128[0] == second);
    u32 address = 1;
    FUN_00129910(0x600, &address);
    CHECK(address == 0);
}

void TestLists() {
    StartWithList();
    CHECK(sLastRequest.kind == 0x105 && sLastRequest.name == 1);
    CHECK(sLastRequest.size == 0x10000 + 16 * sizeof(GxRequest));
    const GxCmdlist* first = gNngxState.boundCmdlist;
    const u32 start = D_006A3A88;
    CHECK(first->buffer == start && first->bufferSize == 0x10000 && D_006A3A8C == start + 0x10000);
    CHECK(first->requestCapacity == 16 && first->state == 0x300 && Get(0x207) == 1 && Get(0x208) == start);
    CHECK(reinterpret_cast<u32*>(first->requests) == At(start) + 0x10000 / 4);

    // An odd number of commands takes three more, and an even one four.
    Write(0x41, 5);
    CHECK(Get(0x202) == 8);
    FUN_001486e4();
    CHECK(Get(0x202) == 32 && first->requestCount == 1 && first->requests[0].type == 1);
    CHECK(first->requests[0].args[0] == start && first->requests[0].args[1] == 32 && first->requests[0].args[2] == 0);
    CHECK(At(start)[0] == 5 && At(start)[1] == 0xF0041);
    CheckEnd(At(start + 8));
    FUN_0012961c(); // nothing to end
    CHECK(Get(0x202) == 32 && first->requestCount == 1);
    Write(0x42, 6);
    Write(0x43, 7);
    FUN_0012961c();
    CHECK(Get(0x202) == 80 && first->requestCount == 2);
    CHECK(first->requests[1].args[0] == start + 32 && first->requests[1].args[1] == 48);
    CHECK(first->requests[1].args[2] == 4);
    CHECK(At(start + 48)[0] == 0 && At(start + 48)[1] == 0x8025E);
    CheckEnd(At(start + 56));

    // Another list, which the first one is left for and goes on after. The steps are those of 0x11644C, which calls
    // code that mm3d-decomp has not matched.
    u32 names[2];
    FUN_0011b050(2, names);
    CHECK(names[0] == 2 && names[1] == 3);
    Write(0x44, 8);
    const u32 bound = Get(0x207);
    nngxBindCmdlist(names[0]);
    CHECK(Get(0x207) == 2 && Get(0x208) == 0 && D_006A3A8C == 0 && first->usedBytes == 88);
    FUN_00136b5c(); // it has no memory yet
    FUN_0011ae00(0x100, 2);
    Write(0x45, 9);
    FUN_00136b5c();
    CHECK(Get(0x202) == 0 && gNngxState.boundCmdlist->requestCount == 0);
    nngxBindCmdlist(bound);
    CHECK(gNngxState.boundCmdlist == first && Get(0x208) == start + 88);
    FUN_00136b5c();
    CHECK(Get(0x208) == start && first->requestCount == 0 && first->requests[1].args[1] == 0);

    // New memory in place of the old
    void* old = At(start);
    FUN_0011ae00(0x200, 1);
    CHECK(sLastReleased == old && first->bufferSize == 0x200 && Get(0x208) != start);
    nngxBindCmdlist(0);
    CHECK(Get(0x207) == 0 && Get(0x208) == 0);
}

// The game's pair of lists, with the size, the count and the kind that 0x1073A0 gives it. Its commands are added to the
// list that is bound.
void TestListPair() {
    StartWithList();
    Unk12522C pair = {};
    FUN_00115af8(&pair, 0x100000, 64, 1, 0);
    CHECK(pair.initialized && pair.lists[0] == 2 && pair.lists[1] == 3 && pair.previousList == 1 && Get(0x207) == 1);
    Write(0x41, 1);
    const GxCmdlist* first = gNngxState.boundCmdlist;
    for (int i = 0; i < 2; i++) {
        FUN_00125404(&pair);
        CHECK(pair.index == 1 - i && Get(0x207) == pair.lists[1 - i] && pair.start == Get(0x208));
        Write(0x42, 2);
        FUN_0012531c(&pair);
        CHECK(pair.used == 32 && pair.maxUsed == 32 && Get(0x207) == 1);
        CheckEnd(At(pair.start + 8));
        FUN_0012522c(&pair);
    }
    // What was there first is ended before the pair's commands come.
    CHECK(first->requestCount == 3 && first->usedBytes == 32);
    CHECK(first->requests[0].args[0] == first->buffer && first->requests[0].args[1] == 32);
    CHECK(first->requests[2].type == 1 && first->requests[2].args[0] == pair.start && first->requests[2].args[1] == 32);
    CHECK(first->requests[2].args[2] == 6 && first->requests[1].args[0] != pair.start);
    CheckEnd(At(first->buffer + 8));
}

// Two frames' lists, as 0x115820 makes them. Its two functions with matched code take the same object.
Unk131970 MakeFrameLists() {
    Unk131970 frame = {};
    FUN_0011b050(2, frame.lists);
    for (int i = 1; i >= 0; i--) {
        nngxBindCmdlist(frame.lists[i]);
        FUN_0011ae00(0x10000, 16);
    }
    return frame;
}

// The copies the game asks for (0x1107F8), of a whole picture and of the left half of each row
void TestRows() {
    Start();
    Unk131970 frame = MakeFrameLists();
    u8* from = static_cast<u8*>(GetGraphicsMemory(kVideoMemory + 0x100000, 0xC8000));
    u8* to = static_cast<u8*>(Allocate(0x10000, 0, 0, 0xC8000));
    for (u32 i = 0; i < 0xC8000; i++) {
        from[i] = static_cast<u8>(i % 251 + 1);
    }
    for (int i = 0; i < 2; i++) {
        const s32 skip = i == 0 ? 0 : 0x1E00;
        for (u32 j = 0; j < 0xC8000; j++) {
            to[j] = 0;
        }
        FUN_001368b4(from, 0x3C00 - skip, skip + 0x400, to, 0x3C00 - skip, skip + 0x400, i == 0 ? 0xBB800 : 0x5DC00);
        const GxCmdlist* list = gNngxState.boundCmdlist;
        CHECK(list->requestCount == 1 && list->requests[0].type == 4 && list->requestsDone == 0 && to[0] == 0);
        CHECK(list->requests[0].args[3] == ((0x3C00u - skip) / 16 << 16 | (skip + 0x400) / 16));
        Graph_RunBoundCmdlist(&frame);
        CHECK(list->requestsDone == 1 && frame.current == 1 - i && Get(0x207) == frame.lists[1 - i]);
        for (u32 j = 0; j < 0xC8000; j++) {
            CHECK(to[j] == (j % 0x4000 < 0x3C00u - skip ? from[j] : 0));
        }
    }
}

// Frames the way the game makes them: it adds to one list, ends it, runs it and goes on with the other.
void TestFrames() {
    OpenCard();
    Start();
    Unk131970 frame = MakeFrameLists();
    for (int i = 0; i < 3; i++) {
        ClearPicture();
        const GxCmdlist* list = gNngxState.boundCmdlist;
        const ColorList color = MakeColorList(i);
        Write(0x25E, 0);
        FUN_001367ac(reinterpret_cast<const u32*>(static_cast<uintptr_t>(color.address - 0xC000000)), color.size);
        FUN_00131970(&frame);
        CHECK(frame.longest == 64 && list->requestCount == 3 && list->requestsDone == 0 && !HasColor(i));
        Graph_RunBoundCmdlist(&frame);
        CHECK(list->requestsDone == 3 && !gNngxState.unk_011 && HasColor(i));
        FUN_00148a14();
    }
    // What is added to the list that ran last runs at once. The other one waits.
    const ColorList color = MakeColorList(0);
    const u32* commands = reinterpret_cast<const u32*>(static_cast<uintptr_t>(color.address - 0xC000000));
    FUN_001367ac(commands, color.size);
    CHECK(HasColor(2));
    nngxBindCmdlist(frame.lists[1 - frame.current]);
    FUN_001367ac(commands, color.size);
    CHECK(HasColor(0) && gNngxState.boundCmdlist->requestsDone == 4);
    nngxBindCmdlist(0);
    nngxRunCmdlist();
    CloseCard();
}

void StopRows() {
    StartWithList();
    AllowStop();
    void* memory = GetGraphicsMemory(kVideoMemory, 1);
    FUN_001368b4(memory, 32, 16, memory, 16, 32, 64);
}

void StopRun() {
    StartWithList();
    FUN_001367ac(reinterpret_cast<const u32*>(0x1000), 16);
    AllowStop();
    nngxRunCmdlist();
}

void StopState() {
    StartWithList();
    gNngxState.boundCmdlist->state = 0x301;
    AllowStop();
    nngxRunCmdlist();
}

void StopListQuestion() {
    StartWithList();
    AllowStop();
    Get(0x206);
}

void StopListMissing() {
    StartWithList();
    AllowStop();
    nngxBindCmdlist(0);
    FUN_001486e4();
}

void StopListFull() {
    StartWithList();
    FUN_0011ae00(32, 4);
    Write(0x41, 1);
    FUN_001486e4();
    CHECK(Get(0x202) == 32);
    FUN_001486cc(8); // and the game itself can write past the end
    AllowStop();
    FUN_001486e4();
}

void StopListRequests() {
    StartWithList();
    FUN_0011ae00(0x100, 1);
    FUN_001486e4();
    AllowStop();
    FUN_001486e4();
}

void StopScreen() {
    AllowStop();
    FUN_0011add0(0x402);
}

void StopArea() {
    AllowStop();
    FUN_0014867c(0x10000);
}

void StopQuestion() {
    AllowStop();
    FUN_00129288(1);
    u32 value;
    FUN_00129910(0x601, &value);
}

void StopUnreachable() {
    AllowStop();
    FUN_00129288(1);
    u32 value = 0;
    gNngxState.unk_128[0]->data = &value;
    FUN_00129910(0x600, &value);
}

const TestCase kCases[] = {
    {"video_memory", TestVideoMemory},
    {"screens", TestScreens},
    {"names", TestNames},
    {"lists", TestLists},
    {"list_pair", TestListPair},
    {"rows", TestRows},
    {"frames", TestFrames},
    {"stop_rows", StopRows},
    {"stop_run", StopRun},
    {"stop_state", StopState},
    {"stop_list_question", StopListQuestion},
    {"stop_list_missing", StopListMissing},
    {"stop_list_full", StopListFull},
    {"stop_list_requests", StopListRequests},
    {"stop_screen", StopScreen},
    {"stop_area", StopArea},
    {"stop_question", StopQuestion},
    {"stop_unreachable", StopUnreachable},
};

} // namespace

int main(int argc, char** argv) {
    return RunCase(kCases, ARRAY_COUNT(kCases), argc, argv);
}
