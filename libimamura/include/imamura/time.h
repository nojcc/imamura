// Time as the 3DS counts it: processor ticks and screen frames.
//
// The public headers use only the compiler's own types and include no system header, because mm3d-decomp declares its own
// size_t and uintptr_t.
#ifndef IMAMURA_TIME_H
#define IMAMURA_TIME_H

namespace Imamura {

typedef unsigned long long Ticks;
typedef unsigned long long Nanoseconds;

// The rate the 3DS's tick counter runs at.
const Ticks kTicksPerSecond = 268111856;

// One frame of the top screen: 414 lines of 451 pixels, at 24 ticks a pixel. That makes 59.83 frames a second.
const Ticks kTicksPerFrame = 24 * 451 * 414;

// Time since the clock started.
Nanoseconds GetTime();
Ticks GetTicks();

// How many frames have started since the clock did, and when a frame starts.
unsigned long long GetFrame();
Nanoseconds GetFrameTime(unsigned long long frame);

Ticks TicksFromTime(Nanoseconds time);

// The first nanosecond at which the tick counter has reached ticks.
Nanoseconds TimeFromTicks(Ticks ticks);

// Replaces the host's clock with one that starts at 0 and moves only when AdvanceClock is called, so that what depends
// on time always runs the same way. Call it before anything reads the clock. AdvanceClock moves it in one go and wakes
// the threads whose wait has ended.
void UseManualClock();
bool IsClockManual();
void AdvanceClock(Nanoseconds time);

} // namespace Imamura

#endif
