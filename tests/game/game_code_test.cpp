// Runs matched code of mm3d-decomp against libimamura, through the bindings. The game functions and variables that code
// needs and that are not part of the test are defined here.
#include "global.h"
#include "grezzo/class_0063bc30.h"
#include "grezzo/os_scoped_lock.h"
#include "sdk/error.h"
#include "unk_5c718c.h"
#include "unk_6a3e14.h"

#include "bindings/bindings.h"
#include "host.h"
#include "imamura/os.h"
#include "imamura/record.h"
#include "imamura/time.h"

using namespace Imamura;

static_assert(sizeof(OsCriticalSection) == sizeof(Lock) && sizeof(OsLightEvent) == sizeof(LightEvent));

extern "C" {

// The game code under test. Structures that only its files define are given here as far as the tests use them.

struct WordUnderLock {
    char unk_000[0x170];
    u32 value;
    char unk_174[0x8];
    OsCriticalSection lock;
};
u32 FUN_00136240(WordUnderLock* self);

struct LookupUnderLock {
    char unk_00[0x4];
    OsCriticalSection lock;
    char unk_10[4];
};
u32 FUN_001562c0(LookupUnderLock* self);

struct Ring {
    char unk_00[0x8];
    s32 capacity;
    char unk_0C[0x28];
    s32 head;
    s32 count;
};
s32 FUN_0016b574(Ring* self, s32* count);
s32 FUN_0016b5ac(Ring* self);

struct GameQueue {
    s32* entries;
    char takers[0x8];
    char putters[0x8];
    OsCriticalSection lock;
    u32 capacity;
    u32 first;
    s32 count;
    s32 takersWaiting;
    s32 puttersWaiting;
};
bool FUN_0015cc28(GameQueue* self, s32* out);

void FUN_00140804(OsCriticalSection* lock);
s32 FUN_00124df0(Unk124DF0* self);
bool FUN_00115770(Unk124DF0* self, void* thread, void* arg);
void FUN_001512fc(void);

// What that code uses of the rest of the game

OsCriticalSection D_007B377C;
Unk6A3E14 D_006A3E14;
u32 D_00656760;
char D_006A4080;
extern const char D_0061FC8C[] = "y2r:u";

static int sCalls = 0;
static int sInside = 0;
static u8 sIsClosing = false;
static Handle sEvent = 0;

u32 FUN_00166c7c(char* part) {
    CHECK(sInside++ == 0);
    SleepFor(1000);
    sInside--;
    return part[0];
}

void FUN_001518c4(void*, s32 count) {
    sCalls += count;
}

void FUN_0017a9c8(SdkResult result) {
    CHECK(!result.IsFailure());
}

uint32_t FUN_001246b8(void) {
    return sIsClosing;
}

s32 FUN_0012384c(void) {
    return false;
}

s32 FUN_001303c0(void) {
    return true;
}

bool FUN_0012f8f4(void) {
    return true;
}

s32 FUN_0013d300(void) {
    return 0;
}

void FUN_0012f814(s32) {
}

void FUN_00124784(void*) {
}

void FUN_001320a0(void* thread) {
    sCalls++;
    CHECK(*(int*)thread == 7);
}

void FUN_001637f4(bool) {
}

void Y2RU_GetTransferEndEvent_ToEvent(u32* handle) {
    *handle = sEvent;
}

// Other functions of offset_tails.cpp call these.
void FUN_005a9430(char*) {
}
void FUN_001fd148(SkelAnime*) {
}
void func_0048E654(void**) {
}
s32 FUN_004cfab0(SkelAnime*) {
    return 0;
}
void FUN_00511728(void**) {
}
s32 SkelAnime_Update(SkelAnime*) {
    return 0;
}
void FUN_001fe8a0(MtxF*, const MtxF*) {
}
}

// Runs a case on the program's first thread, with a clock that only moves when the test moves it.
static void Run(ThreadEntry entry) {
    Bindings::Install();
    UseManualClock();
    CHECK(RunProgram(entry, nullptr, 32, nullptr) == 0);
}

static Handle Go(ThreadEntry entry, void* argument, int priority) {
    const Handle thread = StartThread("game", entry, argument, priority);
    CHECK(thread != 0);
    return thread;
}

// Reading a value under a lock another thread holds waits for that thread.
static void LockWaits() {
    Run([](void*) {
        static WordUnderLock object;
        static u32 seen;
        FUN_0013c6ac(&object.lock);
        FUN_00192be0(&object.lock);
        object.value = 1;
        const Handle reader = Go([](void*) { seen = FUN_00136240(&object); }, nullptr, 10);
        CHECK(seen == 0 && Wait(reader, 0) == kTimedOut);
        object.value = 2;
        FUN_00192c40(&object.lock);
        CHECK(seen == 2 && Wait(reader, 0) == kSignalled);
        // The holder may enter again.
        FUN_00192be0(&object.lock);
        CHECK(FUN_00136240(&object) == 2 && object.lock.count == 1);
        FUN_00140804(&object.lock);
        CHECK(object.lock.count == 0 && object.lock.ownerTls == 0);
    });
}

// Two threads call a function that sleeps inside the lock: the second one waits until the first is out.
static void LockSerialises() {
    Run([](void*) {
        static LookupUnderLock object;
        static u32 results[2];
        FUN_0013c6ac(&object.lock);
        object.unk_10[0] = 9;
        const Handle threads[] = {Go([](void*) { results[0] = FUN_001562c0(&object); }, nullptr, 10),
                                  Go([](void*) { results[1] = FUN_001562c0(&object); }, nullptr, 11)};
        CHECK(sInside == 1);
        AdvanceClock(1000);
        CHECK(results[0] == 9 && results[1] == 0 && sInside == 1);
        AdvanceClock(1000);
        CHECK(results[1] == 9 && sInside == 0);
        CHECK(WaitMany(threads, 2, true, 0, nullptr) == kSignalled);
    });
}

static void RingUnderLock() {
    Run([](void*) {
        Ring ring = {};
        ring.capacity = 3;
        ring.head = 1;
        ring.count = 3;
        s32 count = 0;
        FUN_0013c6ac(&D_007B377C);
        CHECK(FUN_0016b574(&ring, &count) && count == 3);
        CHECK(FUN_0016b5ac(&ring) && ring.head == 2);
        CHECK(FUN_0016b5ac(&ring) && ring.head == 0);
        CHECK(FUN_0016b5ac(&ring) && ring.head == 1 && ring.count == 0);
        CHECK(!FUN_0016b5ac(&ring) && !FUN_0016b5ac(nullptr));
        CHECK(D_007B377C.count == 0 && D_007B377C.ownerTls == 0); // each way out leaves the lock
    });
}

static void QueueTake() {
    Run([](void*) {
        s32 entries[2] = {5, 6};
        GameQueue queue = {};
        queue.entries = entries;
        queue.capacity = 2;
        queue.first = 1;
        queue.count = 2;
        queue.puttersWaiting = 1;
        FUN_0013c6ac(&queue.lock);
        s32 entry = 0;
        CHECK(FUN_0015cc28(&queue, &entry) && entry == 6 && sCalls == 1);
        CHECK(FUN_0015cc28(&queue, &entry) && entry == 5 && queue.first == 1);
        CHECK(!FUN_0015cc28(&queue, &entry) && queue.lock.count == 0);
    });
}

// The game ends a thread with a lock, an event and two callbacks on them.
static void EndThread() {
    Run([](void*) {
        static int thread = 7;
        static Unk124DF0 object;
        static s32 result;
        CHECK(FUN_00115770(&object, &thread, nullptr));
        CHECK(object.unk_0C.state == 1); // signalled
        CHECK(D_006A3E14.args[5] == &object && D_006A3E14.args[8] == &object);
        D_006A3E14.funcs[5](D_006A3E14.args[5]);
        CHECK(object.unk_0C.state == -2); // cleared
        const Handle ender = Go([](void*) { result = FUN_00124df0(&object); }, nullptr, 10);
        CHECK(result == 0 && sCalls == 0 && Wait(ender, 0) == kTimedOut);
        // It waits with the lock held, so a second one has nothing to do.
        CHECK(FUN_00124df0(&object) == 0 && sCalls == 0);
        D_006A3E14.funcs[8](D_006A3E14.args[8]);
        CHECK(result == 1 && sCalls == 1 && Wait(ender, 0) == kSignalled);
        CHECK(FUN_00124df0(&object) == 1 && object.lock.count == 0);
        sIsClosing = true;
        CHECK(!FUN_00115770(&object, &thread, nullptr) && object.lock.count == 0xFFFFFFFF);
    });
}

// The system calls the compiler put inside game code.
static void SystemCallsInGameCode() {
    Run([](void*) {
        u32 handle = NewEvent(true);
        const Handle copy = CopyHandle(handle);
        struct Unk5C713C* object = reinterpret_cast<struct Unk5C713C*>(&handle);
        CHECK(FUN_005c713c(object) == object && handle == 0 && SignalEvent(copy));
        CHECK(FUN_005c713c(object) == object); // does nothing without a handle

        // y2rInit only has a stand-in.
        sEvent = copy;
        FUN_001512fc();
        CallRecord record;
        CHECK(D_00656760 == copy && Wait(copy, 0) == kTimedOut);
        CHECK(GetCallRecord(0x0013D454, &record) && record.count == 1);
        CHECK(record.arguments[0] == (unsigned long long)&D_006A4080);
        CHECK(record.arguments[1] == (unsigned long long)D_0061FC8C);
    });
}

// A thread object's destructor waits for the thread to end, then closes its handle.
static void ThreadObject() {
    Run([](void*) {
        alignas(Unk5C718C) static char bytes[sizeof(Unk5C718C)];
        static bool isDestroyed;
        Unk5C718C* object = reinterpret_cast<Unk5C718C*>(bytes);
        object->handle = Go([](void*) { SleepFor(1000); }, nullptr, 20);
        const Handle thread = object->handle;
        Go([](void* o) { static_cast<Unk5C718C*>(o)->~Unk5C718C(); isDestroyed = true; }, object, 10);
        CHECK(!isDestroyed && object->handle == thread);
        AdvanceClock(1000);
        CHECK(isDestroyed && object->handle == 0 && object->unk_4 == 1);
        CHECK(Wait(thread, 0) == kBadHandle);
    });
}

// The button reader's functions, which game code that is not matched calls, and what it gives
extern "C" {
struct Pad {
    s16 x;
    s16 y;
    s16 secondX;
    s16 secondY;
    u32 held;
    u32 pressed;
    u32 released;
    u8 battery;
    u8 hasSecond;
};
void* FUN_001084a8(void* reader);
void FUN_00114b20(void* reader, s32 inner, s32 outer);
bool FUN_00121de0(void* reader, Pad* pad);
f32 FUN_0012e8d4(void* reader, s16 value);
f32 FUN_0012e8dc(void* deadZone, s16 value);
}

static Pad ReadButtons(void* reader) {
    Pad pad;
    memset(&pad, 0x55, sizeof(pad));
    CHECK(FUN_00121de0(reader, &pad));
    CHECK(pad.secondX == 0 && pad.secondY == 0 && pad.battery == 0 && pad.hasSecond == 0);
    return pad;
}

static bool IsRead(void* reader, u32 held, u32 pressed, u32 released) {
    const Pad pad = ReadButtons(reader);
    return pad.held == held && pad.pressed == pressed && pad.released == released;
}

static void Buttons() {
    OpenInputs();
    static char bytes[168];
    void* reader = FUN_001084a8(bytes);
    CHECK(reader == bytes);

    // One that is held before the first reading was not pressed.
    MoveKey("K", true);
    CHECK(IsRead(reader, PAD_A, 0, 0));
    MoveKey("J", true);
    CHECK(IsRead(reader, PAD_A | PAD_B, PAD_B, 0));
    MoveKey("K", false);
    MoveKey("J", false);
    CHECK(IsRead(reader, 0, 0, PAD_A | PAD_B));

    // SELECT is another START, and only the first and the last of them count.
    MoveKey("Backspace", true);
    CHECK(IsRead(reader, PAD_START, PAD_START, 0));
    MoveKey("Return", true);
    CHECK(IsRead(reader, PAD_START, 0, 0));
    MoveKey("Backspace", false);
    CHECK(IsRead(reader, PAD_START, 0, 0));
    MoveKey("Backspace", true);
    CHECK(IsRead(reader, PAD_START, 0, 0));
    MoveKey("Return", false);
    CHECK(IsRead(reader, PAD_START, 0, 0));
    MoveKey("Backspace", false);
    CHECK(IsRead(reader, 0, 0, PAD_START));
    MoveKey("Backspace", true);
    MoveKey("Return", true);
    CHECK(IsRead(reader, PAD_START, PAD_START, 0));
    MoveKey("Backspace", false);
    MoveKey("Return", false);
    CHECK(IsRead(reader, 0, 0, PAD_START));
    // Changing from one to the other between two readings is a new press.
    MoveKey("Return", true);
    CHECK(IsRead(reader, PAD_START, PAD_START, 0));
    MoveKey("Return", false);
    MoveKey("Backspace", true);
    CHECK(IsRead(reader, PAD_START, PAD_START, 0));
}

static void CirclePad() {
    OpenInputs();
    // The game sets its reader up like this at 0x106488. Its own code changes the dead zone's shape.
    static struct {
        char unk_0000[0x10D8];
        void* reader;
    } owner;
    static char bytes[168];
    owner.reader = FUN_001084a8(bytes);
    MoveKey("D", true);
    CHECK(ReadButtons(owner.reader).x == 105); // the reader's own dead zone goes from 40 to 145
    FUN_00114b20(owner.reader, 46, 145);

    const u32 right = 0x10000000;
    const u32 up = 0x40000000;
    Pad pad = ReadButtons(owner.reader);
    CHECK(pad.x == 99 && pad.y == 0 && pad.held == right);
    CHECK(FUN_0012e8d4(owner.reader, pad.x) == 1.0f && FUN_0012e8d4(owner.reader, pad.y) == 0.0f);
    CHECK(FUN_0012e8d4(owner.reader, 33) == 33.0f / 99.0f && FUN_0012e8d4(owner.reader, -99) == -1.0f);
    CHECK(FUN_0012e8d4(owner.reader, 100) == 1.0f && FUN_0012e8dc(bytes + 8, pad.secondX) == 0.0f);

    MoveKey("W", true); // 110 on both axes
    pad = ReadButtons(owner.reader);
    CHECK(pad.x == 70 && pad.y == 70 && pad.held == (right | up) && pad.pressed == up);
    FUN_0010845c(&owner, false);
    pad = ReadButtons(owner.reader);
    CHECK(pad.x == 74 && pad.y == 74);
    CHECK(FUN_0012e8d4(owner.reader, pad.x) == 74.0f / 109.0f);
    FUN_0010845c(&owner, true);
    CHECK(ReadButtons(owner.reader).x == 70);

    // Each shape has its own limits, which can only be made narrower.
    FUN_00114b20(owner.reader, 10, 200);
    MoveKey("W", false);
    CHECK(ReadButtons(owner.reader).x == 105);
    FUN_0010845c(&owner, false);
    FUN_00114b20(owner.reader, 50, 100);
    CHECK(ReadButtons(owner.reader).x == 50);
    FUN_00114b20(owner.reader, 10, 200);
    CHECK(ReadButtons(owner.reader).x == 109);
    FUN_0010845c(&owner, true);
    CHECK(ReadButtons(owner.reader).x == 105);

    // A new reader starts from the beginning.
    FUN_00114b20(owner.reader, 46, 145);
    CHECK(FUN_001084a8(bytes) == bytes && ReadButtons(bytes).x == 105);
}

static void Touch() {
    OpenInputs();
    TouchInput input = {};
    Input_ReadTouch(&input);
    CHECK(!input.held && !input.pressed && !input.released && !input.repeat);

    MoveStylus(100, 50, true);
    Input_ReadTouch(&input);
    CHECK(input.status.touched && input.status.x == 100 && input.status.y == 50);
    CHECK(input.held == 1 && input.pressed == 1 && input.released == 0 && input.repeat == 1);

    // Held, it repeats at the third read after the first 12, and at every third from there.
    int repeats = 0;
    for (int i = 1; i <= 18; i++) {
        Input_ReadTouch(&input);
        CHECK(input.held == 1 && input.pressed == 0);
        CHECK(input.repeat == (i == 15 || i == 18));
        repeats += input.repeat;
    }
    CHECK(repeats == 2);

    // Let go, the game keeps the last position.
    MoveStylus(200, 60, false);
    Input_ReadTouch(&input);
    CHECK(!input.held && input.released == 1 && input.holdTimer == 0);
    Input_ReadTouch(&input);
    CHECK(!input.released && !input.status.touched && input.status.y == 50);
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"lock_waits", LockWaits},
        {"lock_serialises", LockSerialises},
        {"ring", RingUnderLock},
        {"queue", QueueTake},
        {"end_thread", EndThread},
        {"system_calls", SystemCallsInGameCode},
        {"thread_object", ThreadObject},
        {"buttons", Buttons},
        {"circle_pad", CirclePad},
        {"touch", Touch},
    };
    return RunCase(cases, sizeof(cases) / sizeof(cases[0]), argc, argv);
}
