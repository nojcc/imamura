// Checks the intrinsics and the system calls in compat/armcc.h.
#include "compat/armcc.h"

#include <cstdio>

#include "compat/system_calls.h"
#include "imamura/os.h"

// As the game's code declares them.
__svc(0x19) int Test_ClearEvent(unsigned int handle);
__svc(0x23) int Test_CloseHandle(unsigned int handle);
__svc(0x32) int Test_SendSyncRequest(unsigned int session);

static int sFailures = 0;

static void Check(bool ok, const char* what) {
    if (!ok) {
        std::printf("failed: %s\n", what);
        sFailures++;
    }
}

// On a thread of the program, because waiting needs one.
static void CheckSystemCalls(void*) {
    const Imamura::Handle event = Imamura::NewEvent(true);
    Imamura::SignalEvent(event);
    Check(Imamura::Wait(event, 0) == Imamura::kSignalled, "a signalled event");
    Check(Test_ClearEvent(event) == 0, "system call 0x19 on an event");
    Check(Imamura::Wait(event, 0) == Imamura::kTimedOut, "system call 0x19 clears the event");
    Check(Test_SendSyncRequest(event) == SystemCalls::kInvalidHandle, "system call 0x32 without a service");
    Check(Test_CloseHandle(event) == 0, "system call 0x23 on a handle");
    Check(Test_CloseHandle(event) == SystemCalls::kInvalidHandle, "system call 0x23 on a closed handle");
    Check(Test_ClearEvent(event) == SystemCalls::kInvalidHandle, "system call 0x19 on a closed handle");
}

int main() {
    volatile float minusTwo = -2.0f;
    volatile float nine = 9.0f;
    Check(__fabsf(minusTwo) == 2.0f, "__fabsf of a negative number");
    Check(__fabsf(nine) == 9.0f, "__fabsf of a positive number");
    Check(__sqrtf(nine) == 3.0f, "__sqrtf");
    float root = __sqrtf(minusTwo);
    Check(root != root, "__sqrtf of a negative number is not a number");

    unsigned int first = __current_pc();
    unsigned int second = __current_pc();
    Check(first != 0 && first != second, "__current_pc differs between call sites");

    Check(Imamura::RunProgram(CheckSystemCalls, nullptr, 32, nullptr) == 0, "the program ends");
    return sFailures != 0;
}
