#include "imamura/time.h"

#include "test.h"

using namespace Imamura;

static void Conversion() {
    CHECK(TicksFromTime(1000000000) == 268111856);
    CHECK(TicksFromTime(500000000) == 134055928);
    CHECK(TicksFromTime(3) == 0);
    CHECK(TicksFromTime(4) == 1);
    CHECK(TimeFromTicks(1) == 4);
    // A year: the product of the two rates would overflow.
    const unsigned long long year = 365ull * 24 * 60 * 60;
    CHECK(TicksFromTime(year * 1000000000) == year * 268111856);
    CHECK(TimeFromTicks(year * 268111856) == year * 1000000000);
    for (Ticks ticks = 1; ticks < 1000000000000; ticks = ticks * 3 + 1) {
        CHECK(TicksFromTime(TimeFromTicks(ticks)) == ticks);
        CHECK(TicksFromTime(TimeFromTicks(ticks) - 1) == ticks - 1);
    }
}

static void Frames() {
    UseManualClock();
    CHECK(kTicksPerFrame == 4481136);
    AdvanceClock(1000000000);
    CHECK(GetFrame() == 59);
    AdvanceClock(99000000000);
    CHECK(GetFrame() == 5983);
    for (unsigned long long frame = 1; frame < 100000; frame += 7) {
        CHECK(TicksFromTime(GetFrameTime(frame)) / kTicksPerFrame == frame);
        CHECK(TicksFromTime(GetFrameTime(frame) - 1) / kTicksPerFrame == frame - 1);
    }
}

static void Manual() {
    CHECK(!IsClockManual());
    UseManualClock();
    CHECK(IsClockManual());
    CHECK(GetTime() == 0 && GetTicks() == 0 && GetFrame() == 0);
    AdvanceClock(1500000000);
    AdvanceClock(500000000);
    CHECK(GetTime() == 2000000000);
    CHECK(GetTicks() == 2 * kTicksPerSecond);
}

static void Host() {
    const Nanoseconds start = GetTime();
    const Ticks startTicks = GetTicks();
    while (GetTime() < start + 20000000) {
    }
    CHECK(GetTicks() - startTicks >= TicksFromTime(19000000));
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"conversion", Conversion}, {"frames", Frames}, {"manual", Manual}, {"host", Host}};
    return RunCase(cases, argc, argv);
}
