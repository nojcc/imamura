#include "compat/system_calls.h"

#include "imamura/os.h"

int Imamura_SignalEvent(unsigned int handle) {
    return Imamura::SignalEvent(handle) ? SystemCalls::kSuccess : SystemCalls::kInvalidHandle;
}

int Imamura_WaitSynchronization(unsigned int handle, long long timeout) {
    switch (Imamura::Wait(handle, timeout)) {
    case Imamura::kSignalled:
        return SystemCalls::kSuccess;
    case Imamura::kTimedOut:
        return SystemCalls::kTimedOut;
    case Imamura::kBadHandle:
        break;
    }
    return SystemCalls::kInvalidHandle;
}

int Imamura_ClearEvent(unsigned int handle) {
    return Imamura::ClearEvent(handle) ? SystemCalls::kSuccess : SystemCalls::kInvalidHandle;
}

int Imamura_SendSyncRequest(unsigned int) {
    return SystemCalls::kInvalidHandle;
}

int Imamura_CloseHandle(unsigned int handle) {
    return Imamura::CloseHandle(handle) ? SystemCalls::kSuccess : SystemCalls::kInvalidHandle;
}
