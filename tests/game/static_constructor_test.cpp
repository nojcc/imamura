// Links a file of mm3d-decomp whose constructor copies the current thread's handle before main, and checks that the
// copy names the program's first thread.
#include "global.h"
#include "sdk/result.h"
#include "unk_5c718c.h"

#include "host.h"
#include "imamura/os.h"

using namespace Imamura;

extern Unk5C718C D_006A4054; // what the constructor builds

extern "C" {
extern const u32 D_006306D0;
const u32 D_006306D0 = kCurrentThread;

void FUN_0017a9c8(SdkResult) {
    Fail(__FILE__, __LINE__, "the game's constructor got its copy");
}
}

// The game's objects are not destroyed on the 3DS, and clang can be told the same.
Unk5C718C::~Unk5C718C() {
#ifdef __clang__
    Fail(__FILE__, __LINE__, "the game's object outlives the program");
#endif
}

static bool isChecked;

static void CheckFromAnotherThread(void*) {
    CHECK(GetThreadNumber(D_006A4054.handle) != GetThreadNumber(kCurrentThread));
    CHECK(Wait(D_006A4054.handle, 0) == kTimedOut); // the first thread has not ended
    isChecked = true;
}

static void First(void*) {
    CHECK(GetThreadNumber(kCurrentThread) != 0);
    CHECK(GetThreadNumber(D_006A4054.handle) == GetThreadNumber(kCurrentThread));
    CHECK(StartThread("other", CheckFromAnotherThread, nullptr, 10) != 0);
    CHECK(isChecked);
}

int main() {
    CHECK(D_006A4054.handle != 0 && D_006A4054.handle != kCurrentThread);
    CHECK(RunProgram(First, nullptr, 32, nullptr) == 0);
    return 0;
}
