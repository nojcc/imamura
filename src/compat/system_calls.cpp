#include "compat/system_calls.h"

#include "imamura/os.h"

int Imamura_ClearEvent(unsigned int handle) {
    return Imamura::ClearEvent(handle) ? SystemCalls::kSuccess : SystemCalls::kInvalidHandle;
}

int Imamura_SendSyncRequest(unsigned int) {
    return SystemCalls::kInvalidHandle;
}

int Imamura_CloseHandle(unsigned int handle) {
    return Imamura::CloseHandle(handle) ? SystemCalls::kSuccess : SystemCalls::kInvalidHandle;
}
