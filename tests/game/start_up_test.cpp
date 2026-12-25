// Runs what the game does first against libimamura: its matched code asks for the settings, the buttons and memory,
// takes the screens over from the HOME Menu, and stops for an error. start_up_host.cpp has what else it needs.
#include "global.h"
#include "grezzo/class_0063bc30.h"
#include "grezzo/locked_heap.h"
#include "sdk/applet.h"
#include "sdk/result.h"
#include "sdk/srv.h"
#include "unk_6a3e14.h"

#include "bindings/bindings.h"
#include "bindings/game_types.h"
#include "host.h"
#include "imamura/os.h"
#include "imamura/time.h"

using namespace Imamura;

extern "C" {

// The game code under test, and the functions of the bindings that only code without a match calls
s32 FUN_001356bc(void);
bool FUN_00115770(Unk124DF0* self, void* thread, void* arg);
void FUN_0012fe74(void);
bool FUN_0012f8f4(void);
uint32_t FUN_00124698(void);
uint32_t FUN_001246b8(void);
s32 FUN_0012384c(void);
s32 FUN_00162258(void);
bool FUN_00123d14(void);
bool FUN_00123794(void);
bool FUN_001245e8(void);
bool FUN_00154270(void);
bool FUN_0013f3fc(void);
SdkResult FUN_00124090(u32* sender, void* buffer, u32 size, u32* read, u32* handle, s64 time);
void FUN_00105afc(void);
void* FUN_00108518(void* reader, void* accelerometer, void* device);
bool GyroscopeReader_Read(void* reader, GameMotion* motion);
s32 FUN_0013d300(void);
s32 FUN_001cb5f4(void);
s32 FUN_00161fa4(void);
s32 FUN_0013c47c(void);
s32 FUN_0013c4bc(void);
s32 IRUSER_Disconnect_CheckResult(void);
void* FUN_002ff590(u32 size, const void* tag);
void FUN_001218f0(void* object);
bool FUN_00162278(void* range, u32 size);
s32 APT_AppletUtility_Locked(s32 id, const void* in, u32 inSize, void* out, u32 outSize, s32* result);
SdkResult FUN_001246d8(bool cancel);
s32 FUN_00124488(const void* parameter, s32 size, u32 handle);
void FUN_001622ec(void);
void FUN_0017a9c8(SdkResult result);
void FUN_00114420(s32 result, s32 kind, u32 pc);
SdkResult FUN_001043d4(u32 attributes);
SdkResult FUN_001087b8(void);
u32 FUN_0012f7f0(void);
s32 FUN_0012f804(void);
s32 ndmuInit(void);
s32 NDMU_OverrideDefaultDaemons(u32 daemons);
SdkResult FUN_001547e0(u32 to, u32 command, const void* data, u32 size, u32 handle, s64 time);
SdkResult FUN_005d0698(u32 appId, void* data, u32 size, u32 handle);
s32 APT_CancelLibraryApplet(bool isEnd);
s8 APT_IsRegistered_Locked(s32 appId);
void FUN_005d0df8(void);
void FUN_00123760(void);
void* FUN_001149f0(void* reader, void* hid);
s32 ptmuInit(void);
s32 ptmuExit(void);
void FUN_00162294(u16* counts, u32 hours, s64 from);
SdkResult FUN_001d536c(void* memory, u32 size, u32 receive, u32 receiveCount, u32 send, u32 sendCount, s32 rate);
SdkResult FUN_001d5a00(u32 device);
SdkResult FUN_001d5d44(const void* data, s32 size);
SdkResult FUN_001d5e64(void* data, u32 capacity, u32* size, s32* left, bool isLast);
SdkResult FUN_001d016c(void);
u8 FUN_001d5ca8(void);
void IRUSER_GetSendEvent_ToEvent(u32* event);
void IRUSER_GetReceiveEvent_ToEvent(u32* event);
void IRUSER_GetConnectionStatusEvent_ToEvent(u32* event);
void FUN_0012da54(void* block);
s32 svcCreateMemoryBlock(u32* block, void* address, u32 size, u32 mine, u32 other);
void FUN_001082e4(void);
s32 FUN_0010590c(void);
SdkResult FUN_00105960(u32 size);
void FUN_00105a40(u32 size);
s32 svcQueryMemory(u32* range, u32* page, u32 address);
void FUN_0010f5d0(void* block, u32 size);
void FUN_0010894c(void* memory, u32 size);
void** FUN_0015af6c(void);

// The variables that code uses
extern void* D_006A450C[2];
extern void* D_006A4530[2];
extern u32 D_006B08A8;
extern Unk6A3E14 D_006A3E14;
extern char D_006A3DF8[0x20];
extern u8 D_006A3F0D;
extern OsCriticalSection D_007B2D7C;
extern u32 D_007B2D30[0x18];

void FUN_00124dc0(Unk124DF0* self) {
    FUN_0017a900(&self->unk_0C);
}

static int readings;

void FUN_001227b4(Unk1149F0*) {
    readings++;
}

void FUN_0012285c(Unk1149F0*, Unk1149F0Sample*, s32*, s32) {
    readings++;
}

static int addressRanges;

void FUN_0011bea4(void*, u32, u32) {
    addressRanges++;
}

// Prepares the C++ library for a new thread.
void FUN_0012a0e8(void) {
}

void FUN_001320a0(void*) {
    Fail(__FILE__, __LINE__, "the game's thread goes on");
}
}

static void Run(ThreadEntry entry) {
    Bindings::Install();
    UseManualClock();
    CHECK(RunProgram(entry, nullptr, 32, nullptr) == 0);
}

// The number the game has for the language of its texts, by the languages the player's system prefers.
static void Language() {
    const struct {
        const char* preferred;
        s32 number;
    } kCases[] = {{"en_US", 1}, {"fr_CA", 2}, {"es_MX,en_US", 3}, {"de_DE,fr_FR,en", 2}, {"ja_JP", 1}, {"en,fr", 1}};
    for (u32 i = 0; i < sizeof(kCases) / sizeof(kCases[0]); i++) {
        SetPreferredLanguages(kCases[i].preferred);
        CHECK(FUN_001356bc() == kCases[i].number);
    }
}

static void Settings() {
    f32 camera[8] = {};
    CHECK(CFGU_GetConfigInfoBlk2(camera, sizeof(camera), 0x50005) == 0 && camera[0] == 62.0f && camera[4] == 10.0f);
    u8 sound[4] = {9, 9, 9, 9};
    CHECK(CFGU_GetConfigInfoBlk2(sound, 1, 0x70001) == 0 && sound[0] == 1 && sound[1] == 9);
    // One the game never asks for, and one of another size
    CHECK(CFGU_GetConfigInfoBlk2(sound, 1, 0x70002) == (s32)0xD90103FA);
    CHECK(CFGU_GetConfigInfoBlk2(sound, 4, 0x70001) == (s32)0xD90103FA && sound[1] == 9);
}

// The game gets the screens at once and is never asked for them, nor whether the 3DS may sleep or to close itself.
static void Screens() {
    Run([](void*) {
        static int thread = 7;
        static Unk124DF0 object;
        CHECK(FUN_00115770(&object, &thread, nullptr) && object.lock.count == 0);
        CHECK(D_006A3E14.args[5] == &object && D_006A3E14.args[8] == &object);
        CHECK(!FUN_0012f8f4() && !FUN_00124df0(&object));
        CHECK(!FUN_00124698() && !FUN_001246b8() && !FUN_0012384c() && !FUN_00123d14());
        FUN_0012fe74();
        CHECK(!FUN_00123d14() && !FUN_00123794() && !FUN_001245e8());
        CHECK(FUN_0013f3fc() && !FUN_00154270() && !FUN_00162258());

        u32 values[] = {5, 5, 5};
        CHECK(FUN_00124090(&values[0], NULL, 0, &values[1], &values[2], kForever).value == 0);
        CHECK(values[0] == 0 && values[1] == 0 && values[2] == 0);
        CHECK(FUN_00124090(NULL, NULL, 0, NULL, NULL, kForever).value == 0);
        u8 answer[2] = {5, 5};
        s32 result = 5;
        CHECK(APT_AppletUtility_Locked(4, NULL, 0, answer, 1, &result) == 0);
        CHECK(answer[0] == 0 && answer[1] == 5 && result == 0);
        CHECK(APT_AppletUtility_Locked(4, NULL, 0, NULL, 0, NULL) == 0);

        // The flag the HOME Menu sets to close the game still does.
        D_006A3DF8[6] = 1;
        CHECK(!FUN_00115770(&object, &thread, nullptr));
    });
}

// The game waits for the gyroscope before it reads it for the first time.
static void Devices() {
    OpenInputs();
    TurnRight(500);
    Run([](void*) {
        FUN_00105afc();
        const Handle gyroscope = D_007B2D30[7];
        CHECK(Wait(gyroscope, 0) == kSignalled && Wait(gyroscope, 0) == kSignalled);
        CHECK(D_007B2D30[6] == 0 && D_007B2D30[8] == 0);
        static char reader[16];
        GameMotion motion;
        CHECK(GyroscopeReader_Read(reader, &motion) && motion.direction[0] < 0.9f);
        CHECK(FUN_00108518(reader, NULL, &D_007B2D30[6]) == reader);
        CHECK(GyroscopeReader_Read(reader, &motion) && motion.direction[0] == 1); // a new reader starts level

        CHECK(FUN_0013d300() == (s32)0xE0A04FF8); // the Circle Pad Pro was never opened
        D_006A3F0D = 1;
        FUN_0013c6ac(&D_007B2D7C);
        CHECK(FUN_0013d300() == 0 && D_007B2D7C.count == 0 && D_007B2D7C.ownerTls == 0);
        s32 (*const kConnection[])(void) = {FUN_001cb5f4, FUN_00161fa4, FUN_0013c47c, FUN_0013c4bc,
                                            IRUSER_Disconnect_CheckResult};
        for (u32 i = 0; i < 5; i++) {
            CHECK(kConnection[i]() == (s32)0xD8210FF8);
        }
        CHECK(FUN_001d536c(NULL, 0x1000, 0x7D0, 0x500, 0x200, 0x100, 4).value == (s32)0xD8210FF8);
        CHECK(FUN_001d5a00(1).value == (s32)0xD8210FF8 && FUN_001d016c().value == (s32)0xD8210FF8);
        CHECK(FUN_001d5d44(NULL, 3).value == (s32)0xD8210FF8 && FUN_001d5ca8() == 0);
        u32 size = 5;
        s32 left = 5;
        CHECK(FUN_001d5e64(NULL, 6, &size, &left, false).value == (s32)0xD8210FF8 && size == 0 && left == 0);
        u32 event = 5;
        IRUSER_GetSendEvent_ToEvent(&event);
        IRUSER_GetReceiveEvent_ToEvent(&event);
        IRUSER_GetConnectionStatusEvent_ToEvent(&event);
        CHECK(event == 5);

        static u64 accelerometer[16];
        CHECK(FUN_001149f0(accelerometer, NULL) == accelerometer && readings == 2);
    });
}

static void Memory() {
    for (u32 size = 0; size < 3000; size += 100) {
        u8* block = static_cast<u8*>(FUN_002ff590(size, NULL));
        CHECK(block != NULL && reinterpret_cast<unsigned long>(block) % 8 == 0);
        for (u32 i = 0; i < size; i++) {
            CHECK(block[i] == 0);
            block[i] = 0xFF;
        }
        FUN_00300238(block);
    }
    FUN_00300238(NULL);
    void* range[3] = {};
    CHECK(FUN_00162278(range, 0x1000) && range[0] == NULL);
    FUN_001218f0(range); // has nothing to give back
}

// There are no services. Asking for one works, and gives no session.
static void Services() {
    u32 session = 5;
    CHECK(srvGetServiceHandle(&session, "apt:U", 5, 0).value == 0 && session == 0);
}

// The other programs of the 3DS: the HOME Menu, the keyboard, and the one for the Circle Pad Pro. None is there.
static void Programs() {
    CHECK(FUN_001043d4(0).value == 0 && FUN_001087b8().value == 0 && FUN_0012f7f0() == 0 && FUN_0012f804() == 0);
    CHECK(ndmuInit() == 0 && NDMU_OverrideDefaultDaemons(15) == 0);
    CHECK(FUN_001547e0(0x101, 2, NULL, 0, 0, 0).value == 0);
    s8 isRunning = 5;
    CHECK(APT_IsRegistered(0x401, &isRunning) == 0 && isRunning == 0);
    CHECK(APT_IsRegistered_Locked(0x408) == 0);
    CHECK(FUN_005d07fc(0x401).value == 0 && FUN_005d0b24(0x401).value == 0 && APT_CancelLibraryApplet(false) == 0);
    FUN_005d0df8();
    // What the game gives the keyboard comes back as it was.
    s32 keyboard[] = {1, -1, 2};
    CHECK(FUN_005d0698(0x401, keyboard, sizeof(keyboard), 0).value == 0);
    CHECK(keyboard[0] == 1 && keyboard[1] == -1 && keyboard[2] == 2);
    // The game keeps the first value it is given and no other.
    D_006A450C[1] = &isRunning;
    FUN_00123760();
    D_006A450C[1] = keyboard;
    FUN_00123760();
    CHECK(D_006A4530[1] == &isRunning);

    u32 block = 5;
    CHECK(svcCreateMemoryBlock(&block, keyboard, sizeof(keyboard), 3, 3) == 0 && block == 0);
    FUN_0012da54(NULL);
    FUN_001c1254(NULL);
}

// The game asks for the footsteps of 24 hours, and closes the service it never got.
static void Pedometer() {
    u16 counts[25];
    for (u32 i = 0; i < 25; i++) {
        counts[i] = 9;
    }
    CHECK(ptmuInit() == 0);
    FUN_00162294(counts, 24, 0);
    for (u32 i = 0; i < 24; i++) {
        CHECK(counts[i] == 0);
    }
    CHECK(counts[24] == 9 && ptmuExit() == 0 && D_006B08A8 == 0);
}

// What the code before the game's main function asks for changes nothing.
static void BeforeMain() {
    FUN_001082e4();
    CHECK(addressRanges == 2);
    CHECK(FUN_0010590c() == 0 && FUN_00105960(0x1000).value == 0);
    FUN_00105a40(0x1000);
    u32 range[] = {5, 5, 5, 5, 5};
    u32 page = 5;
    CHECK(svcQueryMemory(range, &page, 0) == 0 && page == 0);
    CHECK(range[0] == 0 && range[1] == 0 && range[2] == 0 && range[3] == 0 && range[4] == 5);
    FUN_0010f5d0(range, 0x1000);
    FUN_0010894c(range, 0x1000);
    CHECK(range[0] == 0 && range[4] == 5);

    // Each thread has its own place for the C++ library's exceptions.
    Run([](void*) {
        static void** first = FUN_0015af6c();
        CHECK(*first == NULL && FUN_0015af6c() == first);
        *first = &first;
        const Handle thread = StartThread(
            "second", [](void*) { CHECK(FUN_0015af6c() != first && *FUN_0015af6c() == NULL); }, nullptr, 20);
        CHECK(Wait(thread, kForever) == kSignalled && *first == &first);
    });
}

static void Close() {
    Run([](void*) {
        CHECK(FUN_001246d8(false).value == 0);
        FUN_00124488(NULL, 0, 0);
        Fail(__FILE__, __LINE__, "the program has ended");
    });
}

// Results that only say how things are do not stop the program, for the two functions that look at that.
static void Information() {
    FUN_0017a9c8(0x08A067F9);      // level 1
    FUN_0017a9c8((s32)0xC8A0CFF0); // level 25
    FUN_0013caf0(0x08A067F9, 0);
    FUN_0013caf0((s32)0xC8A0CFF0, 0);
}

// Each of these stops the program. The test looks at what that prints.

static void Stop17A9C8() {
    AllowStop();
    FUN_0017a9c8((s32)0xD8601837);
}

static void Stop13CAF0() {
    AllowStop();
    FUN_0013caf0((s32)0xE0A0CFF8, 0);
}

static void Stop192E1C() {
    AllowStop();
    FUN_00192e1c((s32)0xC8A0CFF0, 0);
}

static void Stop114420() {
    AllowStop();
    FUN_00114420((s32)0xD8E007F7, 0, 0);
}

static void Stop1622EC() {
    AllowStop();
    FUN_001622ec();
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"language", Language},       {"settings", Settings},       {"services", Services},
        {"screens", Screens},         {"devices", Devices},         {"memory", Memory},
        {"close", Close},             {"information", Information}, {"stop_17a9c8", Stop17A9C8},
        {"stop_13caf0", Stop13CAF0},  {"stop_192e1c", Stop192E1C},  {"stop_114420", Stop114420},
        {"stop_1622ec", Stop1622EC},   {"programs", Programs},      {"pedometer", Pedometer},
        {"before_main", BeforeMain},
    };
    return RunCase(cases, sizeof(cases) / sizeof(cases[0]), argc, argv);
}
