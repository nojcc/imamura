#include "imamura/graphics_requests.h"

#include <cstring>

#include <SDL3/SDL.h>

#include "graphics/service.h"
#include "imamura/memory.h"
#include "imamura/video.h"
#include "test.h"
#include "video/window.h"

using namespace Imamura;
using namespace Imamura::Graphics;

static void Registration() {
    CHECK(gspInit() == 0);
    GraphicsQueues& queues = GetQueues();
    std::memset(&queues, 0xEE, sizeof(queues));
    const Handle event = NewEvent(false);
    Handle memory = 0;
    unsigned char place = 9;
    CHECK(GSPGPU_RegisterInterruptRelayQueue(event, 1, &memory, &place) == kFirstRegistration && place == 0);
    unsigned size = 0;
    CHECK(GetSharedMemory(memory, &size) == &queues && size == 0x1000);
    const InterruptQueue& interrupts = queues.interrupts[0];
    CHECK(interrupts.head == 0 && interrupts.missedTop == 0 && interrupts.missedTouch == 0);
    // All else is the program's to clear.
    CHECK(queues.interrupts[1].head == 0xEEEEEEEE && queues.work[0].head == 0xEEEEEEEE);

    // The caller may close both handles. Only the first registration is special.
    CHECK(CloseHandle(memory) && !GetSharedMemory(memory, &size) && size == 0);
    CHECK(CloseHandle(event) && !GetSharedMemory(event, nullptr));
    CHECK(GSPGPU_UnregisterInterruptRelayQueue() == 0 && GSPGPU_UnregisterInterruptRelayQueue() == 0);
    CHECK(GSPGPU_RegisterInterruptRelayQueue(NewEvent(false), 1, &memory, &place) == 0);
    CHECK(GetSharedMemory(memory, nullptr) == &queues);
    CHECK(GSPGPU_RegisterInterruptRelayQueue(NewEvent(false), 1, &memory, &place) == 0);
}

static void Rights() {
    CHECK(GSPGPU_AcquireRight(0) == 0);
    CHECK(GSPGPU_AcquireRight(0) == 0x2BEB); // success: it has it
    CHECK(GSPGPU_ReleaseRight() == 0 && GSPGPU_ReleaseRight() == 0);
    CHECK(GSPGPU_AcquireRight(0) == 0);
}

static void Memory() {
    CHECK(GSPGPU_FlushDataCache(GetProgramMemory(kProgramMainMemory + 16, 1), 32) == 0);
    CHECK(GSPGPU_FlushDataCache(GetProgramMemory(kProgramVideoMemory, 1), kVideoMemorySize) == 0);
    CHECK(GSPGPU_FlushDataCache(GetProgramMemory(kProgramVideoMemory, 1), kVideoMemorySize + 1) != 0);
    int other = 0;
    CHECK(GSPGPU_FlushDataCache(&other, 4) != 0);
    CHECK(GSPGPU_FlushDataCache(nullptr, 0) != 0);
}

static bool IsWindowBlack() {
    SDL_Surface* surface = Video::ReadWindow();
    CHECK(surface);
    const auto* pixels = static_cast<const unsigned char*>(surface->pixels);
    const bool isBlack = pixels[0] == 0;
    SDL_DestroySurface(surface);
    return isBlack;
}

static void Black() {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    CHECK(OpenWindow("test") && SDL_SetWindowSize(Video::GetWindow(), kTopWidth, kTopHeight + kTouchHeight));
    CHECK(UpdateWindow());
    static unsigned char image[kTopWidth * kTopHeight * 4];
    std::memset(image, 200, sizeof(image));
    ShowImages(image, nullptr);
    CHECK(!IsWindowBlack());
    CHECK(GSPGPU_SetLcdForceBlack(1) == 0 && IsWindowBlack());
    CHECK(GSPGPU_SetLcdForceBlack(0) == 0 && !IsWindowBlack());
    CloseWindow();
}

static void Pictures() {
    ScreenPictures* screens = GetQueues().screens[0];
    screens[0] = {0x0101, {{}, {1, 0x14000000, 0x14100000, 720, 0x41, 1, 0}}, 0};
    screens[1] = {0x0100, {{0, 0x1F000000, 0, 480, 2, 0, 0}, {}}, 0};
    GSPGPU_CaptureInfo info;
    CHECK(GSPGPU_ImportDisplayCaptureInfo(&info) == 0);
    const auto& top = info.screens[0];
    const auto& touch = info.screens[1];
    CHECK(top.leftAddress == 0x14000000 && top.rightAddress == 0x14100000 && top.format == 0x41 && top.rowSize == 720);
    CHECK(touch.leftAddress == 0x1F000000 && touch.rightAddress == 0 && touch.format == 2 && touch.rowSize == 480);
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"registration", Registration}, {"rights", Rights},     {"memory", Memory},
                              {"black", Black},               {"pictures", Pictures}};
    return RunCase(cases, argc, argv);
}
