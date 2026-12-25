// Refreshes the screens as the graphics service does, and takes the interrupts as a program does.
#include <atomic>
#include <chrono>
#include <cstring>

#include <SDL3/SDL.h>

#include "graphics/service.h"
#include "imamura/graphics_requests.h"
#include "imamura/memory.h"
#include "imamura/time.h"
#include "imamura/video.h"
#include "test.h"
#include "video/window.h"

using namespace Imamura;
using namespace Imamura::Graphics;

static Handle event;
static GraphicsQueues* queues;

static void Start() {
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

static bool IsSignalled() {
    static bool isSignalled;
    isSignalled = false;
    static bool hasRun;
    CHECK(!hasRun);
    hasRun = true;
    RunProgram([](void*) { isSignalled = Wait(event, 0) == kSignalled; }, nullptr, 30, nullptr);
    return isSignalled;
}

static void Interrupts() {
    UseManualClock();
    SendInterrupt(kListInterrupt); // nobody is there
    Start();
    SDL_Delay(50); // nothing comes by itself while the clock is moved by hand
    CHECK(Take() == -1);
    RefreshScreens();
    SendInterrupt(kListInterrupt);
    CHECK(Take() == kTopRefreshInterrupt && Take() == kTouchRefreshInterrupt && Take() == kListInterrupt);
    CHECK(Take() == -1);
    // The slots go round.
    for (int i = 0; i < 60; i++) {
        SendInterrupt(kPictureInterrupt);
        SendInterrupt(kCopyInterrupt);
        CHECK(Take() == kPictureInterrupt && Take() == kCopyInterrupt && Take() == -1);
    }
    // Refreshes come without the right to use the chip, too.
    CHECK(GSPGPU_ReleaseRight() == 0);
    RefreshScreens();
    CHECK(Take() == kTopRefreshInterrupt && Take() == kTouchRefreshInterrupt);
    CHECK(GSPGPU_UnregisterInterruptRelayQueue() == 0);
    RefreshScreens();
    CHECK(Take() == -1);
    CHECK(IsSignalled());
}

static void Full() {
    UseManualClock();
    Start();
    InterruptQueue& queue = queues->interrupts[0];
    // Refreshes stop first, and are counted.
    for (int i = 0; i < 31; i++) {
        SendInterrupt(kListInterrupt);
    }
    RefreshScreens();
    RefreshScreens();
    CHECK(queue.missedTop == 1 && queue.missedTouch == 2 && GetByte(queue.head, 1) == 32);
    for (int i = 32; i < kInterruptSlots; i++) {
        SendInterrupt(kCopyInterrupt);
    }
    CHECK(GetByte(queue.head, 1) == 52 && GetByte(queue.head, 2) == 0);
    SendInterrupt(kFillInterrupt);
    CHECK(GetByte(queue.head, 1) == 52 && GetByte(queue.head, 2) == 1);
    for (int i = 0; i < 31; i++) {
        CHECK(Take() == kListInterrupt);
    }
    CHECK(Take() == kTopRefreshInterrupt);
    for (int i = 32; i < kInterruptSlots; i++) {
        CHECK(Take() == kCopyInterrupt);
    }
    CHECK(Take() == -1);
    // The program can turn the refreshes off.
    queue.head = 1 << 24;
    RefreshScreens();
    SendInterrupt(kFillInterrupt);
    CHECK(Take() == kFillInterrupt && Take() == -1 && queue.missedTop == 1);
}

// A lost interrupt does not signal the event.
static void Lost() {
    UseManualClock();
    Start();
    queues->interrupts[0].head = kInterruptSlots << 8;
    SendInterrupt(kFillInterrupt);
    CHECK(!IsSignalled());
}

static void Swap(int screen, unsigned number, const ScreenPicture& picture) {
    ScreenPictures& pictures = queues->screens[0][screen];
    pictures.pictures[number] = picture;
    GetHead(pictures.head) = 1 << 8 | number;
}

static bool IsTaken(int screen) {
    return GetByte(GetHead(queues->screens[0][screen].head), 1) == 0;
}

struct Rgb {
    int red;
    int green;
    int blue;
};

static Rgb GetPixel(int x, int y) {
    SDL_Surface* surface = Video::ReadWindow();
    CHECK(surface);
    Uint8 red, green, blue;
    CHECK(SDL_ReadSurfacePixel(surface, x, y, &red, &green, &blue, nullptr));
    SDL_DestroySurface(surface);
    return {red, green, blue};
}

static bool Is(const Rgb& a, const Rgb& b) {
    return a.red == b.red && a.green == b.green && a.blue == b.blue;
}

static void OpenTestWindow() {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    CHECK(OpenWindow("test") && SDL_SetWindowSize(Video::GetWindow(), kTopWidth, kTopHeight + kTouchHeight));
    CHECK(UpdateWindow());
}

static void Swaps() {
    UseManualClock();
    OpenTestWindow();
    Start();
    // Three bytes a pixel, with more room in each row. The first pixel is the bottom left one.
    constexpr unsigned kAddress = kProgramMainMemory + 0x1000;
    constexpr unsigned kRowSize = 240 * 3 + 48;
    auto* memory = static_cast<unsigned char*>(GetProgramMemory(kAddress, 400 * kRowSize));
    const auto set = [&](int x, int y, const Rgb& color) {
        unsigned char* pixel = memory + x * kRowSize + (239 - y) * 3;
        pixel[0] = static_cast<unsigned char>(color.blue);
        pixel[1] = static_cast<unsigned char>(color.green);
        pixel[2] = static_cast<unsigned char>(color.red);
    };
    set(0, 239, {1, 2, 3});
    set(399, 0, {4, 5, 6});
    set(10, 20, {7, 8, 9});
    Swap(0, 0, {0, kAddress, 0, kRowSize, 0x41, 0, 0});
    CHECK(Is(GetPixel(0, 239), {0, 0, 0}) && !IsTaken(0)); // not before the refresh
    RefreshScreens();
    CHECK(IsTaken(0));
    CHECK(Is(GetPixel(0, 239), {1, 2, 3}) && Is(GetPixel(399, 0), {4, 5, 6}) && Is(GetPixel(10, 20), {7, 8, 9}));
    // What the program writes later is not shown before it says so.
    set(10, 20, {70, 80, 90});
    RefreshScreens();
    CHECK(Is(GetPixel(10, 20), {7, 8, 9}));

    // The other picture, on the other screen, and all the other formats
    constexpr unsigned kTouch = kProgramVideoMemory + 0x400;
    auto* pixel = static_cast<unsigned char*>(GetProgramMemory(kTouch, 320 * 240 * 4)) + 239 * 4;
    const unsigned char bytes[] = {0xFF, 30, 20, 10};
    std::memcpy(pixel, bytes, 4);
    Swap(1, 1, {1, kTouch, 0, 240 * 4, 0, 1, 0});
    RefreshScreens();
    CHECK(IsTaken(1) && Is(GetPixel(40, 240), {10, 20, 30}) && Is(GetPixel(10, 20), {7, 8, 9}));
    const struct {
        unsigned format;
        unsigned short value;
        Rgb color;
    } kSmall[] = {{2, 0x8410, {132, 130, 132}}, {3, 0x8421, {132, 132, 132}}, {4, 0x1230, {17, 34, 51}}};
    for (const auto& [format, value, color] : kSmall) {
        std::memcpy(static_cast<unsigned char*>(GetProgramMemory(kTouch, 480)) + 239 * 2, &value, 2);
        Swap(1, 0, {0, kTouch, 0, 480, format, 0, 0});
        RefreshScreens();
        CHECK(Is(GetPixel(40, 240), color));
    }

    // Bad ones are left out, and the last picture stays. Its last row may end where the memory does.
    const ScreenPicture bad[] = {{0, 0, 0, 480, 2, 0, 0},
                                 {0, kTouch, 0, 480, 5, 0, 0},
                                 {0, kTouch, 0, 0xFFFFFFFF, 2, 0, 0},
                                 {0, kProgramVideoMemory + kVideoMemorySize - 320 * 480 + 1, 0, 480, 2, 0, 0}};
    for (const ScreenPicture& picture : bad) {
        Swap(1, 0, picture);
        RefreshScreens();
        CHECK(IsTaken(1) && Is(GetPixel(40, 240), {17, 34, 51}));
    }
    Swap(1, 0, {0, kProgramVideoMemory + kVideoMemorySize - 320 * 480, 0, 480, 2, 0, 0});
    RefreshScreens();
    CHECK(Is(GetPixel(40, 240), {0, 0, 0}));

    // Only a program with the right to use the chip changes the screens.
    CHECK(GSPGPU_ReleaseRight() == 0);
    Swap(0, 0, {0, kAddress, 0, kRowSize, 0x41, 0, 0});
    RefreshScreens();
    CHECK(!IsTaken(0) && Is(GetPixel(10, 20), {7, 8, 9}));
}

// With the clock, and a thread of the program that waits for interrupts while another swaps the screens
static void Clock() {
    using Time = std::chrono::steady_clock;
    static int counts[2];
    static bool ends;
    static Time::duration time;
    Start();
    const auto run = [](void*) {
        const Handle thread = StartThread("interrupts", [](void*) {
            while (!ends) {
                CHECK(Wait(event, 1'000'000'000) == kSignalled);
                for (int interrupt = Take(); interrupt >= 0; interrupt = Take()) {
                    CHECK(interrupt == kTopRefreshInterrupt || interrupt == kTouchRefreshInterrupt);
                    counts[interrupt - kTopRefreshInterrupt]++;
                }
            }
        }, nullptr, 10);
        while (counts[1] == 0) {
            SleepFor(1'000'000);
        }
        const Time::time_point start = Time::now();
        const int first = counts[1];
        for (unsigned i = 0; counts[1] < first + 30; i++) {
            while (!IsTaken(0)) {
                SleepFor(1'000'000);
            }
            Swap(0, i % 2, {i % 2, kProgramVideoMemory, 0, 720, 1, i % 2, 0});
        }
        time = Time::now() - start;
        ends = true;
        CHECK(Wait(thread, 1'000'000'000) == kSignalled);
    };
    CHECK(RunProgram(run, nullptr, 30, nullptr) == 0);
    // 30 frames last 501 ms. A busy machine may take longer.
    CHECK(counts[0] >= 30 && time > std::chrono::milliseconds(450));
    CHECK(GSPGPU_UnregisterInterruptRelayQueue() == 0);
    // It can start again.
    Handle memory = 0;
    unsigned char place = 0;
    CHECK(GSPGPU_RegisterInterruptRelayQueue(event, 1, &memory, &place) == 0);
    CHECK(GSPGPU_RegisterInterruptRelayQueue(event, 1, &memory, &place) == 0);
    while (Take() < 0) {
        SDL_Delay(1);
    }
    CHECK(GSPGPU_UnregisterInterruptRelayQueue() == 0);
    Swap(0, 0, {0, kProgramVideoMemory, 0, 720, 1, 0, 0});
    SDL_Delay(50);
    CHECK(!IsTaken(0));
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"interrupts", Interrupts}, {"full", Full}, {"lost", Lost}, {"swaps", Swaps}, {"clock", Clock}};
    return RunCase(cases, argc, argv);
}
