#include "audio/requests.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <map>
#include <mutex>
#include <thread>
#include <utility>

#include "audio/chip.h"
#include "audio/stream.h"
#include "imamura/audio.h"
#include "imamura/sound_requests.h"
#include "imamura/time.h"
#include "os/handles.h"

namespace Imamura {
namespace {

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

constexpr int kSuccess = 0;
constexpr int kNoSuchHandle = static_cast<int>(0xD8E007F7); // the kernel's

constexpr std::chrono::nanoseconds kBlockTime{1'000'000'000ll * kSoundBlockLength / kSoundRate};
constexpr unsigned kPlaces = 16; // for finished blocks, which are played in turn
constexpr unsigned kWanted = 8; // about 39 ms
constexpr unsigned kFewest = 2; // with no more than these, a program that is late is not waited for

struct Service {
    std::mutex mutex; // for all but the finished blocks. No function that takes the scheduler's lock runs under it
    std::condition_variable wake;
    Sound::Chip chip;
    bool isLoaded = false;
    bool isMemoryReady = false; // the program has signalled since the last block
    bool stops = false;
    std::thread thread;
    std::map<std::pair<unsigned, unsigned>, Handle> events;
    Handle semaphore = 0;

    // The thread writes a block before it counts it as made, and the sound output reads it before it counts it as
    // taken. So neither has to wait for the other.
    short blocks[kPlaces][kSoundBlockLength * 2] = {};
    std::atomic<unsigned> made{0};
    std::atomic<unsigned> taken{0};
};

// Never destroyed, because the thread and the sound output may still run when the program ends.
Service& GetService() {
    static Service& service = *new Service;
    return service;
}

void TakeBlock(short* samples, void*) {
    Service& service = GetService();
    const unsigned taken = service.taken.load(std::memory_order_relaxed);
    if (taken != service.made.load(std::memory_order_acquire)) {
        std::copy_n(service.blocks[taken % kPlaces], kSoundBlockLength * 2, samples);
        service.taken.store(taken + 1, std::memory_order_release);
    }
}

Handle FindEvent(Service& service, unsigned interrupt, unsigned channel) {
    const auto found = service.events.find({interrupt, channel});
    return found == service.events.end() ? 0 : found->second;
}

// The program is done with the shared memory. Runs under the scheduler's lock.
void OnSemaphore() {
    Service& service = GetService();
    {
        const std::lock_guard lock(service.mutex);
        service.isMemoryReady = true;
        // What the event says is from before. The program would take it for the next block's, and read the memory while
        // the chip writes to it.
        if (const auto turn = Os::FindObject(FindEvent(service, kPipeInterrupt, 2))) {
            turn->isSignalled = false;
        }
    }
    service.wake.notify_one();
}

// Tells the program that a block was made.
void SignalTurn(Service& service) {
    const Os::Call call;
    std::shared_ptr<Os::Object> turn;
    {
        const std::lock_guard lock(service.mutex);
        // If it is ready, this block was made without the program, which now waits for the next one.
        if (!service.isMemoryReady) {
            turn = Os::FindObject(FindEvent(service, kPipeInterrupt, 2));
        }
    }
    if (turn) {
        Os::Signal(*turn);
    }
}

// Unlocks while it tells the program.
void MakeBlock(Service& service, std::unique_lock<std::mutex>& lock, short* samples) {
    const Sound::Chip::Made made = service.chip.MakeBlock(std::exchange(service.isMemoryReady, false), samples);
    const Handle reply = made.hasReplied ? FindEvent(service, kReplyInterrupt, 0) : 0;
    lock.unlock();
    if (made.isOn) {
        SignalTurn(service);
    }
    if (reply) {
        SignalEvent(reply);
    }
    lock.lock();
}

void RunChip() {
    Service& service = GetService();
    std::unique_lock lock(service.mutex);
    Clock::time_point due = Clock::now();
    while (!service.stops) {
        const unsigned made = service.made.load(std::memory_order_relaxed);
        // Without a device the blocks are dropped when their time has come.
        const Clock::time_point now = Clock::now();
        if (Audio::IsOpen()) {
            due = now + kBlockTime;
        }
        for (; due <= now; due += kBlockTime) {
            const unsigned taken = service.taken.load(std::memory_order_relaxed);
            if (taken == made) {
                due = now + kBlockTime;
                break;
            }
            service.taken.store(taken + 1, std::memory_order_relaxed);
        }
        const unsigned ready = made - service.taken.load(std::memory_order_acquire);
        const bool isLate = service.chip.IsOn() && !service.isMemoryReady;
        if (ready >= kWanted || (isLate && ready > kFewest)) {
            // The sound output does not say when it takes a block, because that could make it wait.
            service.wake.wait_for(lock, 1ms);
            continue;
        }
        MakeBlock(service, lock, service.blocks[made % kPlaces]);
        service.made.store(made + 1, std::memory_order_release);
    }
}

void StopChip(Service& service) {
    {
        const std::lock_guard lock(service.mutex);
        service.stops = true;
    }
    service.wake.notify_one();
    if (service.thread.joinable()) {
        service.thread.join();
    }
    service.stops = false;
}

} // namespace

void Sound::MakeNextBlock(short* samples) {
    Service& service = GetService();
    std::unique_lock lock(service.mutex);
    MakeBlock(service, lock, samples);
}

int dspInit() {
    return kSuccess;
}

int DSP_LoadComponent(const void* component, unsigned size, unsigned short, unsigned short, bool* isLoaded) {
    Service& service = GetService();
    if (!service.isLoaded) {
        {
            const std::lock_guard lock(service.mutex);
            service.chip.Load(component, size);
            service.isMemoryReady = false;
        }
        service.isLoaded = true;
        if (!IsClockManual()) {
            service.thread = std::thread(RunChip);
        }
        SetSoundSource(TakeBlock, nullptr);
    }
    if (isLoaded) {
        *isLoaded = true;
    }
    return kSuccess;
}

int DSP_UnloadComponent() {
    Service& service = GetService();
    if (std::exchange(service.isLoaded, false)) {
        SetSoundSource(nullptr, nullptr);
        StopChip(service);
        service.taken = service.made.load();
    }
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
        const Os::Call call;
        Os::FindObject(service.semaphore)->onSignal = OnSemaphore;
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

int DSP_WriteProcessPipe(unsigned channel, const void* buffer, unsigned length) {
    Service& service = GetService();
    Handle event = 0;
    {
        const std::lock_guard lock(service.mutex);
        if (service.chip.Write(channel, buffer, length)) {
            service.isMemoryReady = false; // what was signalled before was for memory that is now cleared
            event = FindEvent(service, kPipeInterrupt, channel);
        }
    }
    if (event) {
        SignalEvent(event);
    }
    return kSuccess;
}

int DSP_ReadPipeIfPossible(unsigned channel, unsigned, void* buffer, unsigned short length,
                           unsigned short* lengthRead) {
    Service& service = GetService();
    const std::lock_guard lock(service.mutex);
    const unsigned read = service.chip.Read(channel, buffer, length);
    if (lengthRead) {
        *lengthRead = static_cast<unsigned short>(read);
    }
    return kSuccess;
}

int DSP_ConvertProcessAddressFromDspDram(unsigned address, void** pointer) {
    *pointer = GetService().chip.GetMemory(address);
    return kSuccess;
}

int DSP_RecvDataIsReady(unsigned short number, bool* isReady) {
    Service& service = GetService();
    const std::lock_guard lock(service.mutex);
    *isReady = number == 0 && service.chip.HasReply();
    return kSuccess;
}

int DSP_RecvData(unsigned short number, unsigned short* value) {
    Service& service = GetService();
    const std::lock_guard lock(service.mutex);
    *value = number == 0 ? service.chip.GetReply() : 0;
    return kSuccess;
}

int DSP_FlushDataCache(const void*, unsigned) {
    return kSuccess;
}

int ForceHeadphoneOut(bool) {
    return kSuccess;
}

} // namespace Imamura
