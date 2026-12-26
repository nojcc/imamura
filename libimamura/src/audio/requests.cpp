#include "audio/requests.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <mutex>
#include <utility>

#include "imamura/audio.h"
#include "imamura/sound_requests.h"
#include "imamura/os.h"

namespace Imamura {
namespace {

constexpr int kSuccess = 0;
constexpr int kNoSuchHandle = static_cast<int>(0xD8E007F7); // the kernel's

// Nothing plays the sounds: the memory a program shares with the chip, and what worked with it, were removed and are to
// be written again.
constexpr int kNoChip = -1;

struct Service {
    std::mutex mutex;
    std::map<std::pair<unsigned, unsigned>, Handle> events;
    Handle semaphore = 0;
};

// Never destroyed, because a program may end while other threads still run.
Service& GetService() {
    static Service& service = *new Service;
    return service;
}

} // namespace

void Sound::MakeNextBlock(short* samples) {
    std::fill_n(samples, kSoundBlockLength * 2, static_cast<short>(0));
}

int dspInit() {
    return kSuccess;
}

int DSP_LoadComponent(const void*, unsigned, unsigned short, unsigned short, bool* isLoaded) {
    std::fprintf(stderr, "Sounds cannot be played: the library's sound chip was removed and is to be written again.\n");
    if (isLoaded) {
        *isLoaded = false;
    }
    return kNoChip;
}

int DSP_UnloadComponent() {
    return kSuccess;
}

int DSP_RegisterInterruptEvents(Handle event, unsigned interrupt, unsigned channel) {
    Service& service = GetService();
    Handle kept = event ? CopyHandle(event) : 0;
    if (event && !kept) {
        return kNoSuchHandle;
    }
    {
        const std::lock_guard lock(service.mutex);
        std::swap(service.events[{interrupt, channel}], kept);
    }
    if (kept) {
        CloseHandle(kept);
    }
    return kSuccess;
}

int DSP_GetSemaphoreHandle(Handle* semaphore) {
    Service& service = GetService();
    if (!service.semaphore) {
        service.semaphore = NewEvent(false);
    }
    *semaphore = CopyHandle(service.semaphore);
    return kSuccess;
}

int DSP_SetSemaphoreMask(unsigned short) {
    return kSuccess;
}

int DSP_SetSemaphore(unsigned short) {
    return kSuccess;
}

int DSP_WriteProcessPipe(unsigned, const void*, unsigned) {
    return kNoChip;
}

int DSP_ReadPipeIfPossible(unsigned, unsigned, void*, unsigned short, unsigned short* lengthRead) {
    if (lengthRead) {
        *lengthRead = 0;
    }
    return kNoChip;
}

int DSP_ConvertProcessAddressFromDspDram(unsigned, void** pointer) {
    *pointer = nullptr;
    return kNoChip;
}

int DSP_RecvDataIsReady(unsigned short, bool* isReady) {
    *isReady = false;
    return kNoChip;
}

int DSP_RecvData(unsigned short, unsigned short* value) {
    *value = 0;
    return kNoChip;
}

int DSP_FlushDataCache(const void*, unsigned) {
    return kSuccess;
}

int ForceHeadphoneOut(bool) {
    return kSuccess;
}

} // namespace Imamura
