// Leaves work in the shared memory as a program does, and looks at what became of it.
#include <algorithm>
#include <cstring>
#include <iterator>
#include <vector>

#include <SDL3/SDL.h>

#include "drawing.h"
#include "graphics/service.h"
#include "imamura/graphics_requests.h"
#include "imamura/memory.h"
#include "imamura/texture.h"
#include "imamura/time.h"
#include "imamura/video.h"
#include "video/window.h"

using namespace Imamura::Graphics;

static Handle event;
static GraphicsQueues* queues;

static constexpr unsigned kVideo = kProgramVideoMemory;
static constexpr unsigned kMain = kProgramMainMemory;

static void Start() {
    UseManualClock();
    event = NewEvent(false);
    Handle memory = 0;
    unsigned char place = 0;
    CHECK(GSPGPU_AcquireRight(0) == 0);
    CHECK(GSPGPU_RegisterInterruptRelayQueue(event, 1, &memory, &place) == kFirstRegistration);
    queues = static_cast<GraphicsQueues*>(GetSharedMemory(memory, nullptr));
}

// The next interrupt, or -1.
static int Take() {
    InterruptQueue& queue = queues->interrupts[0];
    std::atomic<unsigned>& head = GetHead(queue.head);
    unsigned old = head;
    while (GetByte(old, 1) > 0) {
        const int interrupt = queue.slots[GetByte(old, 0)];
        const unsigned next = (GetByte(old, 0) + 1) % kInterruptSlots;
        if (head.compare_exchange_weak(old, (old & 0xFFFF0000) | (GetByte(old, 1) - 1) << 8 | next)) {
            return interrupt;
        }
    }
    return -1;
}

// Puts an item into the queue, and says whether the queue was empty.
static bool Put(const WorkItem& item) {
    WorkQueue& queue = queues->work[0];
    std::atomic<unsigned>& head = GetHead(queue.head);
    unsigned old = head;
    do {
        CHECK(GetByte(old, 1) < kWorkSlots);
        queue.items[(GetByte(old, 0) + GetByte(old, 1)) % kWorkSlots] = item;
    } while (!head.compare_exchange_weak(old, old + (1 << 8)));
    return GetByte(old, 1) == 0;
}

static void Submit(const WorkItem& item) {
    if (Put(item)) {
        CHECK(GSPGPU_TriggerCmdReqQueue() == 0);
    }
}

// Does one item. The interrupt, or -1.
static int Do(const WorkItem& item) {
    Submit(item);
    CHECK(GetByte(GetHead(queues->work[0].head), 0) < kWorkSlots);
    const int interrupt = Take();
    CHECK(Take() == -1);
    return interrupt;
}

static unsigned GetStatus() {
    return GetByte(GetHead(queues->work[0].head), 2);
}

static unsigned char* At(unsigned address, unsigned size = 1) {
    void* memory = GetProgramMemory(address, size);
    CHECK(memory);
    return static_cast<unsigned char*>(memory);
}

static WorkItem CopyItem(unsigned from, unsigned to, unsigned size) {
    return {{0x01000100, from, to, size, 0, 0, 0, 0}};
}

static WorkItem RowItem(unsigned from, unsigned to, unsigned size, unsigned fromRow, unsigned toRow) {
    return {{0x01000104, from, to, size, fromRow, toRow, 8, 0}};
}

static unsigned Pair(unsigned low, unsigned high) {
    return low | high << 16;
}

static WorkItem TransferItem(unsigned from, unsigned fromSize, unsigned to, unsigned toSize, unsigned flags) {
    return {{0x01000103, from, to, fromSize, toSize, flags, 0, 0}};
}

static void Order() {
    Start();
    const unsigned char bytes[] = {1, 2, 3, 4, 5, 6, 7, 8};
    std::memcpy(At(kMain, 8), bytes, 8);
    // Without the right to use the chip, the work waits.
    CHECK(GSPGPU_ReleaseRight() == 0);
    CHECK(Do(CopyItem(kMain, kVideo, 4)) == -1 && GetByte(queues->work[0].head, 1) == 1 && *At(kVideo) == 0);
    CHECK(GSPGPU_AcquireRight(0) == 0);
    CHECK(GSPGPU_TriggerCmdReqQueue() == 0);
    CHECK(Take() == kCopyInterrupt && Take() == -1 && *At(kVideo) == 1);

    // Round the slots, in order: each copies what the one before has copied.
    for (unsigned round = 0; round < 3; round++) {
        for (unsigned i = 0; i < kWorkSlots; i++) {
            Put(CopyItem(i == 0 ? kMain + round : kVideo + 0x100 + i - 1, kVideo + 0x100 + i, 1));
        }
        CHECK(GSPGPU_TriggerCmdReqQueue() == 0);
        CHECK(*At(kVideo + 0x100 + kWorkSlots - 1) == bytes[round]);
        for (int i = 0; i < kWorkSlots; i++) {
            CHECK(Take() == kCopyInterrupt);
        }
        CHECK(Take() == -1 && GetHead(queues->work[0].head) == 1);
    }

    // An item can be the last for now. The program clears the status to go on.
    WorkItem last = CopyItem(kMain, kVideo, 1);
    last.words[0] |= 1 << 16;
    Put(last);
    Put(CopyItem(kMain, kVideo + 1, 1));
    CHECK(GSPGPU_TriggerCmdReqQueue() == 0 && Take() == kCopyInterrupt && Take() == -1 && GetStatus() == 1);
    CHECK(GSPGPU_TriggerCmdReqQueue() == 0 && Take() == -1);
    GetHead(queues->work[0].head) &= ~0xFF0000u;
    CHECK(GSPGPU_TriggerCmdReqQueue() == 0 && Take() == kCopyInterrupt && GetStatus() == 0);

    // The program can stop it, too.
    GetHead(queues->work[0].head) |= 1u << 24;
    Put(CopyItem(kMain, kVideo + 1, 1));
    CHECK(GSPGPU_TriggerCmdReqQueue() == 0 && Take() == -1 && GetStatus() == 1);
    GetHead(queues->work[0].head) &= 0xFFFF;
    CHECK(GSPGPU_TriggerCmdReqQueue() == 0 && Take() == kCopyInterrupt);

    // What fails is told, and the next item is done.
    Put({{9, 0, 0, 0, 0, 0, 0, 0}});
    Put(CopyItem(kMain, kVideo + 1, 1));
    CHECK(GSPGPU_TriggerCmdReqQueue() == 0 && Take() == kCopyInterrupt && Take() == -1);
    CHECK(GetStatus() == 0x80 && queues->work[0].result == 0xE0C02BF4);
    for (int i = 0; i < kWorkSlots; i++) {
        CHECK(Do(CopyItem(kMain, kVideo, 1)) == kCopyInterrupt);
    }
}

// A thread that waits for interrupts leaves the next item each time, as the game's library does.
static void Chain() {
    static int count = 0;
    Start();
    const auto run = [](void*) {
        const Handle thread = StartThread("interrupts", [](void*) {
            while (count < 40) {
                CHECK(Wait(event, 1'000'000'000) == kSignalled);
                for (int interrupt = Take(); interrupt >= 0; interrupt = Take()) {
                    CHECK(interrupt == kCopyInterrupt);
                    count++;
                    CHECK(*At(kMain + static_cast<unsigned>(count)) == 7);
                    if (count < 40) {
                        Submit(CopyItem(kMain + static_cast<unsigned>(count),
                                        kMain + static_cast<unsigned>(count) + 1, 1));
                    }
                }
            }
        }, nullptr, 10);
        *At(kMain) = 7;
        Submit(CopyItem(kMain, kMain + 1, 1));
        CHECK(Wait(thread, 5'000'000'000) == kSignalled);
    };
    CHECK(RunProgram(run, nullptr, 30, nullptr) == 0);
    CHECK(count == 40);
}

static void Copies() {
    Start();
    for (unsigned i = 0; i < 256; i++) {
        *At(kMain + i) = static_cast<unsigned char>(i);
    }
    CHECK(Do(CopyItem(kMain + 3, kVideo + 5, 100)) == kCopyInterrupt);
    CHECK(std::memcmp(At(kMain + 3), At(kVideo + 5), 100) == 0 && *At(kVideo + 105) == 0 && *At(kVideo + 4) == 0);
    // One that is not in the memory is left out, and the program does not wait forever.
    CHECK(Do(CopyItem(kMain, kVideo + kVideoMemorySize - 4, 8)) == kCopyInterrupt);
    CHECK(*At(kVideo + kVideoMemorySize - 4) == 0 && GetStatus() == 0);
    CHECK(Do(CopyItem(0x1000, kVideo, 8)) == kCopyInterrupt);

    // Rows of 32 bytes with 16 between them become rows of 16 with 32 between them. The size is cut to 16 bytes.
    CHECK(Do(RowItem(kMain, kVideo + 0x1000, 64 + 7, Pair(2, 1), Pair(1, 2))) == kPictureInterrupt);
    constexpr unsigned kFrom[] = {0, 16, 48, 64};
    for (unsigned row = 0; row < 4; row++) {
        CHECK(std::memcmp(At(kMain + kFrom[row]), At(kVideo + 0x1000 + row * 48), 16) == 0);
        CHECK(*At(kVideo + 0x1000 + row * 48 + 16) == 0);
    }
    CHECK(*At(kVideo + 0x1000 + 4 * 48 + 1) == 0);
    // Without gaps the widths say nothing.
    CHECK(Do(RowItem(kMain, kVideo + 0x2000, 128, 0, 5)) == kPictureInterrupt);
    CHECK(std::memcmp(At(kMain), At(kVideo + 0x2000), 128) == 0);
    // Only the last row has to fit without its gap.
    CHECK(Do(RowItem(kMain, kVideo + kVideoMemorySize - 80, 32, 0, Pair(1, 3))) == kPictureInterrupt);
    CHECK(*At(kVideo + kVideoMemorySize - 80 + 65) == 17);
    // These are left out.
    *At(kVideo + kVideoMemorySize - 64) = 99;
    CHECK(Do(RowItem(kMain + 32, kVideo + kVideoMemorySize - 64, 32, 0, Pair(1, 3))) == kPictureInterrupt);
    CHECK(*At(kVideo + kVideoMemorySize - 64) == 99);
    CHECK(Do(RowItem(kMain, kVideo, 0, 0, 0)) == kPictureInterrupt);
    CHECK(Do(RowItem(kMain, kVideo, 32, Pair(0, 1), 0)) == kPictureInterrupt);
    CHECK(Do(RowItem(kMain, kVideo, 32, 0, Pair(0, 1))) == kPictureInterrupt);

    // Saying that memory has changed sends no interrupt.
    CHECK(Do({{0x105, kMain, 16, kVideo, 16, 0, 0, 0}}) == -1 && GetStatus() == 0);
    CHECK(Do({{0x105, 0x1000, 16, 0, 0, 0, 0, 0}}) == -1 && GetStatus() == 0);
}

static void Fills() {
    Start();
    const auto fill = [](unsigned first, unsigned firstEnd, unsigned second, unsigned secondEnd, unsigned controls) {
        return Do({{0x01000102, first, 0x44332211, firstEnd, second, 0x88776655, secondEnd, controls}});
    };
    const auto has = [](unsigned address, const std::vector<unsigned char>& bytes) {
        return std::equal(bytes.begin(), bytes.end(), At(address, static_cast<unsigned>(bytes.size())));
    };
    CHECK(fill(kVideo, kVideo + 6, 0, 0, 0x101) == kFillInterrupt);
    CHECK(has(kVideo, {0x11, 0x22, 0x33, 0x11, 0x22, 0x33, 0}));
    CHECK(fill(0, 0, kVideo + 16, kVideo + 24, 0x201 << 16) == kSecondFillInterrupt);
    CHECK(has(kVideo + 16, {0x55, 0x66, 0x77, 0x88, 0x55, 0x66, 0x77, 0x88, 0}));
    // Both at once are one piece of work.
    CHECK(fill(kMain, kMain + 4, kMain + 16, kMain + 20, 0x201 << 16 | 1) == kFillInterrupt);
    CHECK(has(kMain, {0x11, 0x22, 0x11, 0x22, 0}) && has(kMain + 16, {0x55, 0x66, 0x77, 0x88, 0}));
    CHECK(GetStatus() == 0);
    CHECK(fill(0, 0, 0, 0, 0) == -1 && GetStatus() == 0);
    // The program is told about places that are none.
    CHECK(fill(0x1000, 0x2000, 0, 0, 1) == -1);
    CHECK(GetStatus() == 0x80 && queues->work[0].result == 0xE0E02BF5);
    GetHead(queues->work[0].head) &= 0xFFFF;
    queues->work[0].result = 0;
    CHECK(fill(kMain, kMain + 4, kMain + 8, kMain + 8, 1 << 16 | 1) == -1);
    CHECK(GetStatus() == 0x80 && queues->work[0].result == 0xE0E02BF5);
    CHECK(fill(kVideo + 8, kVideo + 12, 0, 0, 1) == kFillInterrupt); // it goes on
}

// Where the pixel of a picture in tiles is, written out for its first tiles.
static unsigned FindTiled(unsigned x, unsigned y, unsigned width) {
    unsigned place = y / 8 * width / 8 + x / 8;
    for (unsigned bit = 4; bit != 0; bit /= 2) {
        place = place * 4 + (y & bit ? 2 : 0) + (x & bit ? 1 : 0);
    }
    return place;
}

static constexpr unsigned kFrom = kMain + 0x1000;
static constexpr unsigned kTo = kVideo + 0x1000;

// The colour the tests give to a pixel, with red in the highest byte
static unsigned MakeColor(unsigned x, unsigned y) {
    return (x * 8) << 24 | (y * 8) << 16 | (x + y) << 8 | 0xFF;
}

static void SetWord(unsigned address, unsigned value) {
    std::memcpy(At(address, 4), &value, 4);
}

static unsigned GetValue(unsigned address, unsigned size) {
    unsigned value = 0;
    std::memcpy(&value, At(address, size), size);
    return value;
}

static void MakeSource(bool isTiled) {
    for (unsigned y = 0; y < 16; y++) {
        for (unsigned x = 0; x < 24; x++) {
            SetWord(kFrom + (isTiled ? FindTiled(x, y, 24) : y * 24 + x) * 4, MakeColor(x, y));
        }
    }
}

static void Transfers() {
    Start();
    MakeSource(true);
    const unsigned size = Pair(24, 16);
    const auto each = [](unsigned width, unsigned height, auto&& check) {
        for (unsigned y = 0; y < height; y++) {
            for (unsigned x = 0; x < width; x++) {
                CHECK(check(x, y));
            }
        }
    };
    // Tiles to rows, as they go to a screen
    CHECK(Do(TransferItem(kFrom, size, kTo, size, 0)) == kPictureInterrupt);
    each(24, 16, [](unsigned x, unsigned y) { return GetValue(kTo + (y * 24 + x) * 4, 4) == MakeColor(x, y); });
    // The other formats, and only a part of it
    CHECK(Do(TransferItem(kFrom, size, kTo, Pair(20, 9), 1 << 12 | 4)) == kPictureInterrupt);
    each(20, 9, [](unsigned x, unsigned y) { return GetValue(kTo + (y * 20 + x) * 3, 3) == MakeColor(x, y) >> 8; });
    const auto getSmall = [](unsigned index) { return GetValue(kTo + index * 2, 2); };
    CHECK(Do(TransferItem(kFrom, size, kTo, size, 2 << 12)) == kPictureInterrupt);
    CHECK(getSmall(15 * 24 + 23) == (23u << 11 | (120u >> 2) << 5 | 38u >> 3));
    CHECK(Do(TransferItem(kFrom, size, kTo, size, 3 << 12)) == kPictureInterrupt);
    CHECK(getSmall(15 * 24 + 23) == (23u << 11 | 15u << 6 | (38u >> 3) << 1 | 1));
    CHECK(Do(TransferItem(kFrom, size, kTo, size, 4 << 12)) == kPictureInterrupt);
    CHECK(getSmall(15 * 24 + 23) == (11u << 12 | 7u << 8 | 2u << 4 | 15));
    // And back from one of them: 4 bits become 8.
    CHECK(Do(TransferItem(kTo, size, kTo + 0x1000, size, 4 << 8 | 1 << 1 | 1 << 5)) == kPictureInterrupt);
    CHECK(GetValue(kTo + 0x1000 + (15 * 24 + 23) * 4, 4) == 0xBB7722FF);
    // Upside down
    CHECK(Do(TransferItem(kFrom, size, kTo, size, 1)) == kPictureInterrupt);
    each(24, 16, [](unsigned x, unsigned y) { return GetValue(kTo + (y * 24 + x) * 4, 4) == MakeColor(x, 15 - y); });
    // Half as wide, then half as high too
    CHECK(Do(TransferItem(kFrom, size, kTo, size, 1 << 24)) == kPictureInterrupt);
    each(12, 16, [](unsigned x, unsigned y) {
        return GetValue(kTo + (y * 12 + x) * 4, 4) == ((x * 16 + 4) << 24 | y * 8 << 16 | (2 * x + y) << 8 | 0xFF);
    });
    CHECK(Do(TransferItem(kFrom, size, kTo, Pair(16, 16), 2 << 24 | 1 << 5)) == kPictureInterrupt);
    each(8, 8, [](unsigned x, unsigned y) {
        return GetValue(kTo + FindTiled(x, y, 8) * 4, 4) ==
               ((x * 16 + 4) << 24 | (y * 16 + 4) << 16 | (2 * x + 2 * y + 1) << 8 | 0xFF);
    });
    // Tiles to tiles, and rows to tiles
    CHECK(Do(TransferItem(kFrom, size, kTo, size, 1 << 5)) == kPictureInterrupt);
    each(24, 16, [](unsigned x, unsigned y) { return GetValue(kTo + FindTiled(x, y, 24) * 4, 4) == MakeColor(x, y); });
    MakeSource(false);
    CHECK(Do(TransferItem(kFrom, size, kTo, Pair(16, 8), 1 << 1)) == kPictureInterrupt);
    each(16, 8, [](unsigned x, unsigned y) { return GetValue(kTo + FindTiled(x, y, 16) * 4, 4) == MakeColor(x, y); });

    // These are left out, with the interrupt.
    SetWord(kTo, 0x12345678);
    SetWord(kVideo + kVideoMemorySize - 4, 0x12345678);
    const WorkItem bad[] = {
        TransferItem(kFrom, size, kTo, size, 5 << 8),
        TransferItem(kFrom, size, kTo, size, 5 << 12),
        TransferItem(kFrom, size, kTo, size, 3 << 24),
        TransferItem(kFrom, size, kTo, Pair(25, 16), 0),
        TransferItem(kFrom, size, kTo, Pair(24, 17), 0),
        TransferItem(kFrom, size, kTo, 24, 0),
        TransferItem(kFrom, size, kTo, 16 << 16, 0),
        TransferItem(kFrom, Pair(20, 16), kTo, Pair(16, 16), 0),
        TransferItem(kFrom, Pair(24, 12), kTo, Pair(16, 8), 0),
        TransferItem(kFrom, size, kTo, Pair(12, 8), 1 << 1),
        TransferItem(kFrom, size, kTo, Pair(16, 12), 1 << 1),
        TransferItem(kFrom, size, kTo, Pair(16, 16), 1 << 1 | 1 << 24),
        TransferItem(0x1000, size, kTo, size, 0),
        TransferItem(kFrom, size, 0x1000, size, 0),
        TransferItem(kFrom, size, kVideo + kVideoMemorySize - 24 * 16 * 4 + 4, size, 0),
    };
    for (const WorkItem& item : bad) {
        CHECK(Do(item) == kPictureInterrupt && GetStatus() == 0);
        CHECK(GetValue(kTo, 4) == 0x12345678 && GetValue(kVideo + kVideoMemorySize - 4, 4) == 0x12345678);
    }
}

struct Rgb {
    int red;
    int green;
    int blue;
};

static Rgb GetWindowPixel(int x, int y) {
    SDL_Surface* surface = Video::ReadWindow();
    CHECK(surface);
    Uint8 red, green, blue;
    CHECK(SDL_ReadSurfacePixel(surface, x, y, &red, &green, &blue, nullptr));
    SDL_DestroySurface(surface);
    return {red, green, blue};
}

static bool IsSame(const Rgb& a, const Rgb& b) {
    return a.red == b.red && a.green == b.green && a.blue == b.blue;
}

static void OpenTestWindow() {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    CHECK(OpenWindow("test") && SDL_SetWindowSize(Video::GetWindow(), kTopWidth, kTopHeight + kTouchHeight));
    CHECK(UpdateWindow());
}

static void Swap(int screen, unsigned address, unsigned rowSize, unsigned format) {
    ScreenPictures& pictures = queues->screens[0][screen];
    pictures.pictures[0] = {0, address, 0, rowSize, format, 0, 0};
    GetHead(pictures.head) = 1 << 8;
}

// A whole frame without a graphics card: both screens are cleared, turned into what a screen takes, and shown.
static void Frame() {
    Start();
    OpenTestWindow();
    constexpr unsigned kTop = kVideo;
    constexpr unsigned kTouch = kVideo + 480 * 400 * 4;
    constexpr unsigned kTopScreen = kMain + 0x100000;
    constexpr unsigned kTouchScreen = kMain + 0x200000;
    CHECK(Do({{2, kTop, 0x102030FF, kTop + 480 * 400 * 4, kTouch, 0x405060FF, kTouch + 240 * 320 * 4,
               0x201 | 0x201 << 16}}) == kFillInterrupt);
    // Another colour in the first tile, which is at the bottom left
    CHECK(Do({{2, kTop, 0x708090FF, kTop + 256, 0, 0, 0, 0x201}}) == kFillInterrupt);
    CHECK(Do(TransferItem(kTop, Pair(480, 400), kTopScreen, Pair(480, 400), 1 << 24 | 1 << 12)) == kPictureInterrupt);
    CHECK(Do(TransferItem(kTouch, Pair(240, 320), kTouchScreen, Pair(240, 320), 1 << 12)) == kPictureInterrupt);
    Swap(0, kTopScreen, 720, 0x41);
    Swap(1, kTouchScreen, 720, 1);
    RefreshScreens();
    CHECK(Take() == kTopRefreshInterrupt && Take() == kTouchRefreshInterrupt);
    CHECK(IsSame(GetWindowPixel(200, 100), {0x10, 0x20, 0x30}));
    CHECK(IsSame(GetWindowPixel(7, 236), {0x70, 0x80, 0x90}) && IsSame(GetWindowPixel(8, 236), {0x10, 0x20, 0x30}));
    CHECK(IsSame(GetWindowPixel(7, 235), {0x10, 0x20, 0x30}));
    CHECK(IsSame(GetWindowPixel(200, 300), {0x40, 0x50, 0x60}));
}

// Lists that draw. The picture is 16 by 16, and its left half is red.
static constexpr Pixel kRed = {255, 0, 0, 255};

static WorkItem ListItem(const std::function<void(CommandWriter&)>& add) {
    CommandWriter writer(kList, 0x40000);
    SetDefaults(writer);
    LoadPlainProgram(writer);
    add(writer);
    const unsigned size = writer.Finish();
    CHECK(size != 0);
    return {{0x01000101, kMain + (kList - kMainMemory), size, 0, 0, 0, 0, 1}};
}

static void AddLeftHalf(CommandWriter& writer) {
    std::vector<Vertex> vertices = Cover(kRed);
    std::vector<Vertex> second = vertices;
    // Two triangles that cover the left half
    const float corners[6][2] = {{-1, -1}, {0, -1}, {0, 1}, {-1, -1}, {0, 1}, {-1, 1}};
    vertices.insert(vertices.end(), second.begin(), second.end());
    for (int i = 0; i < 6; i++) {
        std::copy_n(corners[i], 2, vertices[i].position);
    }
    AddDraw(writer, vertices);
}

static unsigned Expect(unsigned x) {
    return x < 8 ? 0xFF0000FF : kFillColor;
}

static void Drawn() {
    OpenDevice();
    Start();
    const unsigned size = kSize * kSize * 4;
    const unsigned from = kVideo + (kColor - kVideoMemory);
    const unsigned depth = kVideo + (kDepth - kVideoMemory);
    const auto draw = [&] {
        CHECK(Do({{2, from, kFillColor, from + size, depth, 0xFFFFFF, depth + size, 0x201 | 0x201 << 16}}) ==
              kFillInterrupt);
        CHECK(Do(ListItem(AddLeftHalf)) == kListInterrupt);
    };
    const auto check = [](unsigned address, unsigned rowWidth, bool isTiled) {
        for (unsigned y = 0; y < kSize; y++) {
            for (unsigned x = 0; x < kSize; x++) {
                const unsigned place = isTiled ? FindTiled(x, y, rowWidth) : y * rowWidth + x;
                CHECK(GetValue(address + place * 4, 4) == Expect(x));
            }
        }
    };
    const unsigned dimensions = Pair(kSize, kSize);
    // What was drawn is in none of the memory until a copy needs it there.
    draw();
    CHECK(GetValue(from, 4) == kFillColor);
    CHECK(Do(TransferItem(from, dimensions, kMain + 0x100000, dimensions, 0)) == kPictureInterrupt);
    check(kMain + 0x100000, kSize, false);
    draw();
    CHECK(Do(CopyItem(from, kMain + 0x110000, size)) == kCopyInterrupt);
    check(kMain + 0x110000, kSize, true);
    draw();
    CHECK(Do(RowItem(from, kMain + 0x120000, size, Pair(4, 4), 0)) == kPictureInterrupt); // no whole tiles
    CHECK(GetValue(kMain + 0x120000, 4) == Expect(0) && GetValue(kMain + 0x120000 + 64, 4) == Expect(4));

    draw();
    CHECK(Do(RowItem(from, kMain + 0x130000, 256, Pair(8, 24), Pair(8, 16))) == kPictureInterrupt); // half a tile
    CHECK(GetValue(kMain + 0x130000, 4) == Expect(0) && GetValue(kMain + 0x130000 + 384, 4) == Expect(0));
    CHECK(GetValue(kMain + 0x130000 + 128, 4) == 0);
    draw();
    CHECK(Do(RowItem(from, kMain + 0x170000, size, Pair(32, 0), Pair(32, 1))) == kPictureInterrupt); // a smaller gap
    CHECK(GetValue(kMain + 0x170000 + 528, 4) == Expect(0) && GetValue(kMain + 0x170000 + 512, 4) == 0);
    draw();
    CHECK(Do(TransferItem(from, dimensions, kMain + 0x140000, dimensions, 1 << 5 | 1)) == kPictureInterrupt);
    check(kMain + 0x140000, kSize, true);
    draw();
    CHECK(Do(TransferItem(from, dimensions, kMain + 0x150000, dimensions, 1 << 5 | 1 << 24)) == kPictureInterrupt);
    for (unsigned x = 0; x < 8; x++) {
        CHECK(GetValue(kMain + 0x150000 + FindTiled(x, 9, 8) * 4, 4) == Expect(2 * x));
    }

    // Copies as textures stay on the card, and a draw shows them.
    const unsigned to = kVideo + 0x20000;
    const auto show = [&](unsigned address, int width, int height) {
        return Do(ListItem([=](CommandWriter& writer) {
            writer.Write(kTexturesOn, 1);
            const unsigned values[] = {0, static_cast<unsigned>(width) << 16 | static_cast<unsigned>(height), 0, 0,
                                       GetChipAddress(address) / 8};
            writer.WriteFollowing(kTexture0, values, 5);
            writer.Write(kTexture0Format, kRgba8);
            SetStage(writer, kStage0, 0x00030003);
            AddDraw(writer, Cover());
        })) == kListInterrupt && GetMissingFeature(0) == nullptr;
    };
    const auto has = [&](int x, int y, Pixel expected) {
        unsigned char pixels[kSize * kSize * 4];
        CHECK(TransferPicture(kColor, kSize, kSize, false, pixels));
        const unsigned char* pixel = &pixels[((kSize - 1 - x) * kSize + y) * 4];
        return pixel[0] == expected.red && pixel[1] == expected.green && pixel[2] == expected.blue;
    };
    draw();
    CHECK(Do(TransferItem(from, dimensions, to, dimensions, 1 << 5)) == kPictureInterrupt);
    CHECK(GetValue(to, 4) == 0);
    CHECK(show(to, kSize, kSize) && has(7, 3, kRed) && has(8, 3, kBackground));
    draw();
    CHECK(Do(TransferItem(from, dimensions, to + 0x1000, dimensions, 1 << 5 | 2 << 24)) == kPictureInterrupt);
    CHECK(GetValue(to + 0x1000, 4) == 0);
    CHECK(show(to + 0x1000, 8, 8) && has(7, 3, kRed) && has(8, 3, kBackground));
    // Into the last rows of a texture of 32 by 32, which are its lower part in memory and its upper one drawn, with the
    // gap that a wider picture needs: the first 16 of 32 pixels.
    CHECK(Do({{2, to + 0x2000, 0x010203FF, to + 0x3000, 0, 0, 0, 0x201}}) == kFillInterrupt);
    draw();
    CHECK(Do(RowItem(from, to + 0x2000 + 32 * 16 * 4, size, Pair(32, 0), Pair(32, 32))) == kPictureInterrupt);
    CHECK(GetValue(to + 0x2000 + 32 * 16 * 4, 4) == 0x010203FF);
    CHECK(show(to + 0x2000, 32, 32));
    // Each pixel stands for two of the texture.
    CHECK(has(3, 12, kRed) || has(3, 3, kRed));
    CHECK(has(5, 12, kBackground) || has(5, 3, kBackground));
    CHECK(has(12, 12, {1, 2, 3, 255}) && has(12, 3, {1, 2, 3, 255}));
    // Memory that has changed since is newer than what was drawn.
    draw();
    SetWord(from, 0xAABBCCFF);
    CHECK(GSPGPU_FlushDataCache(At(from), 4) == 0);
    CHECK(Do(TransferItem(from, dimensions, to, dimensions, 1 << 5)) == kPictureInterrupt);
    CHECK(GetValue(to, 4) == 0xAABBCCFF);

    // Each way to change a texture's memory changes the texture, and each leaves what was drawn beside it.
    const unsigned source = kMain + 0x160000;
    CHECK(Do({{2, source, 0x0000FFFF, source + 0x400, 0, 0, 0, 0x201}}) == kFillInterrupt);
    const WorkItem changes[] = {CopyItem(source, to, 256), RowItem(source, to, 256, 0, Pair(16, 16)),
                                TransferItem(source, Pair(8, 8), to, Pair(8, 8), 1 << 1)};
    for (const WorkItem& change : changes) {
        CHECK(Do({{2, to, 0x00FF00FF, to + size, 0, 0, 0, 0x201}}) == kFillInterrupt);
        CHECK(show(to, kSize, kSize) && has(3, 12, {0, 255, 0, 255}) && has(3, 3, {0, 255, 0, 255}));
        CHECK(Do(change) == kPictureInterrupt || change.words[0] == 0x01000100);
        CHECK(show(to, kSize, kSize) && (has(3, 12, {0, 0, 255, 255}) || has(3, 3, {0, 0, 255, 255})));
        draw();
        CHECK(Do(TransferItem(from, dimensions, to, dimensions, 1 << 5)) == kPictureInterrupt);
        CHECK(Do(change) == kPictureInterrupt || change.words[0] == 0x01000100);
        CHECK(GetValue(to, 4) == 0x0000FFFF && GetValue(to + 256 + 4, 4) == Expect(9));
        CHECK(show(to, kSize, kSize) && has(12, 3, kBackground) && has(12, 12, kBackground));
    }
}

// A list that can't be run sends its interrupt all the same.
static void Lists() {
    Start();
    CHECK(Do({{1, 0x1000, 16, 0, 0, 0, 0, 0}}) == kListInterrupt && GetStatus() == 0);
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"order", Order}, {"chain", Chain},         {"copies", Copies}, {"fills", Fills},
                              {"lists", Lists}, {"transfers", Transfers}, {"frame", Frame},   {"drawn", Drawn}};
    return RunCase(cases, argc, argv);
}
