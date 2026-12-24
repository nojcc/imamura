#include "imamura/time.h"

#include <atomic>

#include <SDL3/SDL_timer.h>

#include "os/scheduler.h"

namespace Imamura {
namespace {

constexpr Nanoseconds kSecond = 1000000000;

std::atomic<bool> manual{false};
std::atomic<Nanoseconds> manualTime{0};

} // namespace

Nanoseconds GetTime() {
    return manual ? manualTime.load() : SDL_GetTicksNS();
}

// Whole seconds are converted apart from the rest, because the product of the two would not fit in 64 bits.
Ticks TicksFromTime(Nanoseconds time) {
    return time / kSecond * kTicksPerSecond + time % kSecond * kTicksPerSecond / kSecond;
}

Nanoseconds TimeFromTicks(Ticks ticks) {
    return ticks / kTicksPerSecond * kSecond +
           (ticks % kTicksPerSecond * kSecond + kTicksPerSecond - 1) / kTicksPerSecond;
}

Ticks GetTicks() {
    return TicksFromTime(GetTime());
}

unsigned long long GetFrame() {
    return GetTicks() / kTicksPerFrame;
}

Nanoseconds GetFrameTime(unsigned long long frame) {
    return TimeFromTicks(frame * kTicksPerFrame);
}

void UseManualClock() {
    manualTime = 0;
    manual = true;
}

bool IsClockManual() {
    return manual;
}

void AdvanceClock(Nanoseconds time) {
    manualTime += time;
    Os::OnClockAdvanced();
}

} // namespace Imamura
