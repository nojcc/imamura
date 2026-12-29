// Runs the game's matched code that uses Nintendo's graphics library against the port's functions for it. Where no
// matched code makes a call, or it needs code without a match, the test makes the same call itself.
#include "global.h"
#include "grezzo/class_0063ba7c.h"

#include "host.h"
#include "imamura/memory.h"

using namespace Imamura;

extern "C" {
void FUN_0011add0(u32 screen);
void FUN_00114fdc(void);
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
// the sizes of the screens and the mode. It also keeps the two functions the game gives it for memory.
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
    {"stop_screen", StopScreen},
    {"stop_area", StopArea},
    {"stop_question", StopQuestion},
    {"stop_unreachable", StopUnreachable},
};

} // namespace

int main(int argc, char** argv) {
    return RunCase(kCases, ARRAY_COUNT(kCases), argc, argv);
}
