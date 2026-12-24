#include "imamura/os.h"

#include <chrono>
#include <csignal>
#include <string>
#include <thread>

#include "imamura/time.h"
#include "test.h"

using namespace Imamura;

static_assert(sizeof(Lock) == 12 && sizeof(LightEvent) == 8, "the 3DS's own sizes");

// What the threads of a case did, in order. Only one of them runs at a time, so it needs no lock of its own; the thread
// sanitizer checks that.
static std::string trace;

static void Run(ThreadEntry main, int priority = 32) {
    CHECK(RunProgram(main, nullptr, priority, nullptr) == 0);
}

static void RunManual(ThreadEntry main, int priority = 32) {
    UseManualClock();
    Run(main, priority);
}

// Starts a thread that runs a function without captures.
static Handle Go(ThreadEntry entry, int priority, const char* name = "test") {
    const Handle thread = StartThread(name, entry, nullptr, priority);
    CHECK(thread != 0);
    return thread;
}

static Handle GoLetter(char letter, int priority) {
    static char letters[128];
    letters[static_cast<int>(letter)] = letter;
    return StartThread("letter", [](void* c) { trace += *static_cast<char*>(c); }, &letters[static_cast<int>(letter)],
                       priority);
}

// Scheduling

static void Priority() {
    RunManual([](void*) {
        GoLetter('c', 33);
        GoLetter('d', 33);
        GoLetter('b', 32);
        trace += '1';
        GoLetter('a', 31); // higher: runs before StartThread returns
        trace += '2';
        const Handle last = GoLetter('e', 63);
        CHECK(Wait(last, kForever) == kSignalled);
        CHECK(trace == "1a2bcde");
    });
}

static void GiveWay() {
    RunManual([](void*) {
        GoLetter('a', 32);
        GoLetter('z', 33);
        trace += '1';
        SleepFor(0); // only to the same priority
        trace += '2';
        SleepFor(0);
        CHECK(trace == "1a2");
    });
}

static void Sleep() {
    RunManual(
        [](void*) {
            Go([](void*) { SleepFor(300); trace += 'c'; }, 10);
            Go([](void*) { SleepFor(100); trace += 'a'; SleepFor(300); trace += 'd'; }, 20);
            Go([](void*) { SleepFor(200); trace += 'b'; }, 30);
            AdvanceClock(99);
            CHECK(trace.empty());
            AdvanceClock(1);
            CHECK(trace == "a");
            AdvanceClock(250); // both end; the higher priority goes first
            CHECK(trace == "acb");
            AdvanceClock(50);
            CHECK(trace == "acbd");
        },
        kLowestPriority);
}

// A thread whose sleep has ended takes the processor at the running thread's next call.
static void Interrupt() {
    Run([](void*) {
        static bool woke;
        const Nanoseconds start = GetTime();
        Go([](void*) { SleepFor(5000000); woke = true; }, 10);
        while (!woke) {
            CHECK(GetTime() - start < 10000000000);
            GetThreadNumber(kCurrentThread);
        }
        CHECK(GetTime() - start >= 5000000);
    });
}

static void SleepLength() {
    Run([](void*) {
        for (int i = 0; i < 20; i++) {
            const Nanoseconds start = GetTime();
            SleepFor(100000);
            CHECK(GetTime() - start >= 100000);
        }
    });
}

static void Numbers() {
    RunManual([](void*) {
        const unsigned int own = GetThreadNumber(kCurrentThread);
        const Handle a = GoLetter('a', 40);
        const Handle b = GoLetter('b', 40);
        CHECK(own != 0 && GetThreadNumber(a) != own && GetThreadNumber(b) != own);
        CHECK(GetThreadNumber(a) != GetThreadNumber(b));
        const Handle event = NewEvent(false);
        CHECK(GetThreadNumber(event) == 0 && GetThreadNumber(12345) == 0);
        CHECK(Wait(a, kForever) == kSignalled && Wait(a, 0) == kSignalled);
    });
}

static void Frame() {
    RunManual([](void*) {
        Go(
            [](void*) {
                for (unsigned long long frame = 1; frame <= 60; frame++) {
                    CHECK(WaitForNextFrame() == frame);
                    CHECK(GetFrame() == frame);
                    trace += '.';
                }
            },
            10);
        for (int i = 0; i < 999; i++) {
            AdvanceClock(1000000);
        }
        CHECK(trace.size() == 59);
        AdvanceClock(4000000);
        CHECK(trace.size() == 60);
    });
}

static void FrameRate() {
    Run([](void*) {
        WaitForNextFrame();
        const Nanoseconds start = GetTime();
        const unsigned long long frame = GetFrame();
        for (int i = 0; i < 30; i++) {
            WaitForNextFrame();
        }
        CHECK(GetFrame() >= frame + 30);
        CHECK(GetTime() - start >= 480000000); // 30 frames are 501 ms
    });
}

// Locks

static Lock lock;

static void LockNesting() {
    RunManual([](void*) {
        InitLock(&lock);
        CHECK(lock.state == 1 && lock.holder == 0 && lock.count == 0);
        EnterLock(&lock);
        EnterLock(&lock);
        CHECK(TryEnterLock(&lock));
        CHECK(lock.state == -1 && lock.holder == GetThreadNumber(kCurrentThread) && lock.count == 3);
        LeaveLock(&lock);
        LeaveLock(&lock);
        Wait(Go([](void*) { CHECK(!TryEnterLock(&lock)); }, 10), kForever);
        LeaveLock(&lock);
        CHECK(lock.state == 1 && lock.holder == 0);
        Wait(Go([](void*) { CHECK(TryEnterLock(&lock)); LeaveLock(&lock); }, 10), kForever);
        CHECK(lock.state == 1);
    });
}

static void LockOrder() {
    RunManual([](void*) {
        InitLock(&lock);
        EnterLock(&lock);
        const auto enter = [](void* letter) {
            EnterLock(&lock);
            trace += *static_cast<const char*>(letter);
            LeaveLock(&lock);
        };
        static char letters[] = "abcd";
        StartThread("b", enter, &letters[1], 20);
        StartThread("c", enter, &letters[2], 20);
        StartThread("a", enter, &letters[0], 10);
        const Handle last = StartThread("d", enter, &letters[3], 40);
        SleepFor(0);
        CHECK(lock.state == -4); // three wait; the fourth has not run
        LeaveLock(&lock);
        CHECK(trace == "abc");
        Wait(last, kForever);
        CHECK(trace == "abcd" && lock.state == 1);
    });
}

// Threads of three priorities enter, sleep and give way at random moments inside and outside the lock.
static void LockStress() {
    Run([](void*) {
        static int inside, total;
        constexpr int kThreads = 9, kRounds = 400;
        InitLock(&lock);
        Handle threads[kThreads];
        for (int i = 0; i < kThreads; i++) {
            static int seeds[kThreads];
            seeds[i] = i + 1;
            threads[i] = StartThread(
                "stress",
                [](void* seed) {
                    unsigned int random = *static_cast<int*>(seed) * 7919;
                    for (int round = 0; round < kRounds; round++) {
                        random = random * 1103515245 + 12345;
                        EnterLock(&lock);
                        CHECK(++inside == 1);
                        if (random >> 16 & 1) {
                            SleepFor(random >> 17 & 1 ? 1000 : 0);
                        }
                        total++;
                        CHECK(--inside == 0);
                        LeaveLock(&lock);
                        if (random >> 18 & 1) {
                            SleepFor(random >> 19 & 1 ? 1000 : 0);
                        }
                    }
                },
                &seeds[i], 20 + i % 3);
        }
        CHECK(WaitMany(threads, kThreads, true, kForever, nullptr) == kSignalled);
        CHECK(total == kThreads * kRounds);
        CHECK(lock.state == 1 && lock.holder == 0 && lock.count == 0);
    });
}

// Events

static LightEvent light;

static void LightOnce() {
    RunManual([](void*) {
        InitLightEvent(&light, false);
        CHECK(light.state == -1 && !TryWaitLightEvent(&light));
        SignalLightEvent(&light);
        SignalLightEvent(&light); // no more than one passes
        CHECK(light.state == 0 && TryWaitLightEvent(&light) && !TryWaitLightEvent(&light));
        SignalLightEvent(&light);
        ClearLightEvent(&light);
        CHECK(light.state == -1);
        Go([](void*) { WaitLightEvent(&light); trace += 'b'; }, 20);
        Go([](void*) { WaitLightEvent(&light); trace += 'a'; }, 10);
        SignalLightEvent(&light);
        CHECK(trace == "a" && light.state == -1);
        SignalLightEvent(&light);
        CHECK(trace == "ab" && light.state == -1);
    });
}

static void LightSticky() {
    RunManual([](void*) {
        InitLightEvent(&light, true);
        CHECK(light.state == -2);
        ClearLightEvent(&light);
        CHECK(light.state == -2 && !TryWaitLightEvent(&light));
        Go([](void*) { WaitLightEvent(&light); trace += 'b'; }, 20);
        Go([](void*) { WaitLightEvent(&light); trace += 'a'; }, 10);
        SignalLightEvent(&light);
        CHECK(trace == "ab" && light.state == 1);
        WaitLightEvent(&light);
        CHECK(TryWaitLightEvent(&light) && light.state == 1);
        ClearLightEvent(&light);
        CHECK(light.state == -2);
    });
}

static Handle events[3];

static void Events() {
    RunManual([](void*) {
        events[0] = NewEvent(false);
        events[1] = NewEvent(true);
        CHECK(Wait(events[0], 0) == kTimedOut);
        SignalEvent(events[0]);
        CHECK(Wait(events[0], 0) == kSignalled && Wait(events[0], 0) == kTimedOut);
        SignalEvent(events[1]);
        CHECK(Wait(events[1], 0) == kSignalled && Wait(events[1], 0) == kSignalled);
        ClearEvent(events[1]);
        CHECK(Wait(events[1], 0) == kTimedOut);
        for (const Handle& event : {std::ref(events[0]), std::ref(events[1])}) {
            const auto wait = [](void* e) { Wait(*static_cast<Handle*>(e), kForever); trace += 'x'; };
            StartThread("x", wait, const_cast<Handle*>(&event), 10);
            StartThread("x", wait, const_cast<Handle*>(&event), 10);
        }
        SignalEvent(events[0]);
        CHECK(trace == "x");
        SignalEvent(events[1]);
        CHECK(trace == "xxx");
    });
}

static void WaitAll() {
    RunManual([](void*) {
        for (Handle& event : events) {
            event = NewEvent(false);
        }
        Go(
            [](void*) {
                int index = -1;
                CHECK(WaitMany(events, 3, false, kForever, &index) == kSignalled && index == 1);
                trace += 'a';
                CHECK(WaitMany(events, 3, true, kForever, nullptr) == kSignalled);
                trace += 'b';
            },
            10);
        SignalEvent(events[1]);
        CHECK(trace == "a");
        SignalEvent(events[2]);
        SignalEvent(events[0]);
        CHECK(trace == "a" && Wait(events[0], 0) == kSignalled); // a wait for all takes none until it can take all
        SignalEvent(events[1]);
        CHECK(trace == "a");
        SignalEvent(events[0]);
        CHECK(trace == "ab");
        for (const Handle event : events) {
            CHECK(Wait(event, 0) == kTimedOut);
        }
    });
}

static void Timeouts() {
    RunManual(
        [](void*) {
            events[0] = NewEvent(false);
            const auto wait = [](void*) { trace += Wait(events[0], 1000) == kTimedOut ? 't' : 's'; };
            Go(wait, 10);
            AdvanceClock(999);
            CHECK(trace.empty());
            AdvanceClock(1);
            CHECK(trace == "t");
            Go(wait, 10);
            SignalEvent(events[0]);
            CHECK(trace == "ts");
            AdvanceClock(5000);
            CHECK(trace == "ts");
        },
        kLowestPriority);
}

static void CopyOfCurrentThread() {
    // Before the program starts, a copy names its first thread.
    static Handle first[2];
    first[0] = CopyHandle(kCurrentThread);
    first[1] = CopyHandle(kCurrentThread);
    CHECK(first[0] != 0 && first[1] != 0 && first[0] != first[1]);
    RunManual([](void*) {
        CHECK(GetThreadNumber(first[0]) == GetThreadNumber(kCurrentThread));
        CHECK(GetThreadNumber(first[1]) == GetThreadNumber(kCurrentThread));
        Go([](void*) {
            CHECK(GetThreadNumber(first[0]) != GetThreadNumber(kCurrentThread) && Wait(first[0], 0) == kTimedOut);
            trace += 'a';
        }, 10);
        CHECK(trace == "a");
        // Once it has started, the host's threads have nothing to copy.
        std::thread([] { CHECK(CopyHandle(kCurrentThread) == 0); }).join();

        static Handle self;
        const Handle thread = Go([](void*) { self = CopyHandle(kCurrentThread); SleepFor(5); }, 10);
        CHECK(self != 0 && self != thread && self != kCurrentThread);
        CHECK(GetThreadNumber(self) == GetThreadNumber(thread) && GetThreadNumber(self) != GetThreadNumber(kCurrentThread));
        CHECK(CloseHandle(thread) && Wait(self, 0) == kTimedOut);
        AdvanceClock(5);
        CHECK(Wait(self, kForever) == kSignalled && CloseHandle(self));
    });
}

static void Handles() {
    RunManual([](void*) {
        const Handle event = NewEvent(true);
        const Handle copy = CopyHandle(event);
        CHECK(event != 0 && copy != 0 && copy != event);
        CHECK(CloseHandle(event) && !CloseHandle(event));
        CHECK(Wait(event, 0) == kBadHandle && !SignalEvent(event) && !ClearEvent(event) && CopyHandle(event) == 0);
        CHECK(SignalEvent(copy) && Wait(copy, 0) == kSignalled);
        const Handle both[] = {copy, event};
        CHECK(WaitMany(both, 2, false, 0, nullptr) == kBadHandle);
        // A thread goes on after its handle is closed, and a wait after its event's is.
        events[0] = copy;
        ClearEvent(copy);
        events[1] = CopyHandle(copy);
        CHECK(CloseHandle(Go([](void*) { Wait(events[0], kForever); trace += 'a'; }, 10)));
        CloseHandle(copy);
        SignalEvent(events[1]);
        CHECK(trace == "a");
    });
}

// Queues

static Queue queue;
static void* entries[4];
static char items[64];

static void QueueOrder() {
    RunManual([](void*) {
        InitQueue(&queue, entries, 4);
        void* entry = nullptr;
        CHECK(!TryTake(&queue, &entry));
        for (int round = 0; round < 3; round++) { // so that it wraps around
            for (int i = 0; i < 4; i++) {
                CHECK(TryPut(&queue, &items[i]));
            }
            CHECK(!TryPut(&queue, &items[9]) && queue.count == 4);
            for (int i = 0; i < 3; i++) {
                CHECK(Take(&queue) == &items[i]);
            }
            Put(&queue, &items[4]);
            CHECK(TryTake(&queue, &entry) && entry == &items[3]);
            CHECK(Take(&queue) == &items[4] && queue.count == 0);
        }
    });
}

static void QueueWaiting() {
    RunManual([](void*) {
        InitQueue(&queue, entries, 1);
        Go([](void*) { CHECK(Take(&queue) == &items[0]); trace += 'a'; }, 10);
        Go([](void*) { CHECK(Take(&queue) == &items[1]); trace += 'b'; }, 20);
        CHECK(queue.takersWaiting == 2);
        Put(&queue, &items[0]);
        CHECK(trace == "a");
        CHECK(TryPut(&queue, &items[1]));
        CHECK(trace == "ab" && queue.takersWaiting == 0);
        Go([](void*) { Put(&queue, &items[2]); trace += 'c'; Put(&queue, &items[3]); trace += 'd'; }, 10);
        CHECK(trace == "abc" && queue.puttersWaiting == 1);
        CHECK(Take(&queue) == &items[2]);
        CHECK(trace == "abcd" && Take(&queue) == &items[3]);
        CHECK(queue.puttersWaiting == 0 && queue.count == 0);
    });
}

static void QueueStress() {
    Run([](void*) {
        static int taken[64];
        constexpr int kRounds = 100;
        InitQueue(&queue, entries, 4);
        Handle threads[8];
        for (int i = 0; i < 8; i++) {
            const auto put = [](void*) {
                for (int round = 0; round < kRounds * 16; round++) {
                    Put(&queue, &items[round % 64]);
                }
            };
            const auto take = [](void*) {
                for (int round = 0; round < kRounds * 16; round++) {
                    taken[static_cast<char*>(Take(&queue)) - items]++;
                    if (round % 50 == 0) {
                        SleepFor(1000);
                    }
                }
            };
            threads[i] = i % 2 ? Go(put, 20 + i % 3) : Go(take, 20 + i % 3);
        }
        CHECK(WaitMany(threads, 8, true, kForever, nullptr) == kSignalled);
        for (const int count : taken) {
            CHECK(count == kRounds);
        }
        CHECK(queue.count == 0 && queue.takersWaiting == 0 && queue.puttersWaiting == 0);
    });
}

// The host, the end and the watchdog

static void Host() {
    // The host may make them too, which it does here before anything else can use them.
    InitLightEvent(&light, false);
    events[0] = NewEvent(false);
    InitQueue(&queue, entries, 4);
    const int code = RunProgram(
        [](void*) {
            SignalLightEvent(&light);
            CHECK(Wait(events[0], kForever) == kSignalled);
            CHECK(Take(&queue) == &items[5]);
            trace = "done";
        },
        nullptr, 32, [] {
            if (TryWaitLightEvent(&light)) {
                SignalEvent(events[0]);
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                TryPut(&queue, &items[5]);
            }
        });
    CHECK(code == 0 && trace == "done");
}

static void Exit() {
    const int code = RunProgram(
        [](void*) {
            InitLock(&lock);
            EnterLock(&lock);
            Go([](void*) { EnterLock(&lock); }, 10);
            Go([](void*) { SleepFor(kForever + 1000000000000); }, 10);
            Go([](void*) { ExitProgram(7); trace += '!'; }, 20);
            trace += '!';
        },
        nullptr, 32, nullptr);
    CHECK(code == 7 && trace.empty());
}

static void HostExit() {
    const int code = RunProgram(
        [](void*) {
            for (;;) {
                GetThreadNumber(kCurrentThread);
            }
        },
        nullptr, 32, [] { ExitProgram(3); });
    CHECK(code == 3);
}

static std::string report;
static int reports;

// Runs for about 100 ms after the first report, to see that there is only one, or for the given time without one.
static void Watch(ThreadEntry main, int milliseconds) {
    SetWatchdogLimit(50000000);
    SetReportHandler([](const char* text) {
        reports++;
        report = text;
    });
    static int loopsLeft;
    static bool wasReported;
    loopsLeft = milliseconds;
    CHECK(RunProgram(main, nullptr, 32, [] {
              std::this_thread::sleep_for(std::chrono::milliseconds(1));
              if (reports > 0 && !wasReported) {
                  wasReported = true;
                  loopsLeft = 100;
              }
              if (--loopsLeft == 0) {
                  ExitProgram(1);
              }
          }) == 1);
}

static bool Reported(const char* text) {
    return report.find(text) != std::string::npos;
}

static void WatchdogSpin() {
    Watch([](void*) {
        Go([](void*) {}, 40, "starved");
        for (;;) {
            std::this_thread::yield();
        }
    }, 20000);
    CHECK(reports == 1 && Reported("Thread 1, main, keeps the processor") && Reported("starved, priority 40: ready"));
}

static void WatchdogDeadlock() {
    Watch([](void*) {
        InitLock(&lock);
        EnterLock(&lock);
        Go([](void*) { EnterLock(&lock); }, 10, "blocked");
        InitLightEvent(&light, false);
        WaitLightEvent(&light);
    }, 20000);
    CHECK(reports == 1 && Reported("Every thread waits") && Reported("blocked, priority 10: waiting for the lock at") &&
          Reported("main, priority 32: waiting for the light event"));
}

static void WatchdogQuiet() {
    Watch([](void*) {
        Go([](void*) { SleepFor(1000000000000); }, 10);
        const Nanoseconds start = GetTime();
        while (GetTime() - start < 150000000) { // alone, so it keeps the processor from nobody
        }
        SleepFor(1000000000000);
    }, 400);
    CHECK(reports == 0);
}

static void ExpectAbort(const char* text) {
    static const char* expected;
    expected = text;
    SetReportHandler([](const char* text) { report = text; });
    std::signal(SIGABRT, [](int) { std::_Exit(Reported(expected) ? 0 : 1); });
}

static void Stop() {
    ExpectAbort("out of cheese\n  thread 1, main, priority 32: running");
    Run([](void*) { StopWithReport("out of cheese"); });
    CHECK(!"it aborts");
}

static void HostWait() {
    ExpectAbort("SleepFor was called on a thread StartThread did not start.");
    SleepFor(1);
    CHECK(!"it aborts");
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"priority", Priority},
        {"give_way", GiveWay},
        {"sleep", Sleep},
        {"interrupt", Interrupt},
        {"sleep_length", SleepLength},
        {"numbers", Numbers},
        {"frame", Frame},
        {"frame_rate", FrameRate},
        {"lock_nesting", LockNesting},
        {"lock_order", LockOrder},
        {"lock_stress", LockStress},
        {"light_once", LightOnce},
        {"light_sticky", LightSticky},
        {"events", Events},
        {"wait_all", WaitAll},
        {"timeouts", Timeouts},
        {"handles", Handles},
        {"copy_of_current_thread", CopyOfCurrentThread},
        {"queue_order", QueueOrder},
        {"queue_waiting", QueueWaiting},
        {"queue_stress", QueueStress},
        {"host", Host},
        {"exit", Exit},
        {"host_exit", HostExit},
        {"watchdog_spin", WatchdogSpin},
        {"watchdog_deadlock", WatchdogDeadlock},
        {"watchdog_quiet", WatchdogQuiet},
        {"stop", Stop},
        {"host_wait", HostWait},
    };
    return RunCase(cases, argc, argv);
}
