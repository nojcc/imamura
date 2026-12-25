#include "imamura/graphics_requests.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <map>
#include <mutex>
#include <thread>
#include <utility>

#include "graphics/service.h"
#include "imamura/graphics.h"
#include "imamura/memory.h"
#include "imamura/time.h"
#include "imamura/video.h"

namespace Imamura {

using namespace Graphics;

// Where the 3DS's own programs expect them.
static_assert(sizeof(GraphicsQueues) == 0x1000 && offsetof(InterruptQueue, slots) == 12);
static_assert(offsetof(GraphicsQueues, screens) == 0x200 && sizeof(ScreenPictures) == 0x40);
static_assert(offsetof(GraphicsQueues, work) == 0x800 && sizeof(WorkQueue) == 0x200);
static_assert(offsetof(WorkQueue, items) == 0x20 && sizeof(WorkItem) == 0x20);

namespace {

enum Result : unsigned {
    kSuccess = 0,
    kHasRightAlready = 0x2BEB,
    kNoRight = 0xD8202A06,
    kNotInMemory = 0xE0E02BF5,
    kNoSuchRegister = 0xE0E02A01,
    kWrongSize = 0xE0E02BEC,
    kUnevenSize = 0xE0E02BF2,
    kNoSuchPriority = 0xE0E02BE8,
};

struct Service {
    std::mutex mutex; // for all but the queues. No function that takes the scheduler's lock runs under it
    bool hasRight = false;
    bool wasRegistered = false;
    Handle event = 0;
    std::map<unsigned, unsigned> registers; // those that were written
    alignas(8) GraphicsQueues queues{};

    std::thread refresher; // runs while the program is registered
    std::condition_variable wake;
    bool stops = false;
};

// Never destroyed, because other threads may still run when the program ends.
Service& GetService() {
    static Service& service = *new Service;
    return service;
}

int Answer(Result result) {
    return static_cast<int>(result);
}

Result CheckRegisters(const Service& service, unsigned address, unsigned size) {
    constexpr unsigned kEnd = 0x420000;
    constexpr unsigned kMostBytes = 0x80;
    if (!service.hasRight) {
        return kNoRight;
    }
    if (address % 4 != 0 || address >= kEnd) {
        return kNoSuchRegister;
    }
    if (size > kMostBytes) {
        return kWrongSize;
    }
    return size % 4 == 0 ? kSuccess : kUnevenSize;
}

int WriteRegisters(unsigned address, const unsigned* data, unsigned size, const unsigned* mask) {
    Service& service = GetService();
    const std::lock_guard lock(service.mutex);
    const Result result = CheckRegisters(service, address, size);
    for (unsigned i = 0; result == kSuccess && i < size / 4; i++) {
        unsigned& value = service.registers[address + i * 4];
        value = mask ? (value & ~mask[i]) | (data[i] & mask[i]) : data[i];
    }
    return Answer(result);
}

// Changes the event, and closes the handle for the one before.
void SetEvent(Handle event) {
    Service& service = GetService();
    {
        const std::lock_guard lock(service.mutex);
        std::swap(service.event, event);
    }
    if (event) {
        CloseHandle(event);
    }
}

// Refreshes the screens at the start of every frame. One whose time has passed is left out, as when the computer slept.
void RunRefresher() {
    Service& service = GetService();
    std::unique_lock lock(service.mutex);
    unsigned long long frame = GetFrame();
    while (true) {
        frame = std::max(frame + 1, GetFrame());
        const Nanoseconds due = GetFrameTime(frame);
        const Nanoseconds now = GetTime();
        const std::chrono::nanoseconds rest(due > now ? due - now : 0);
        if (service.wake.wait_for(lock, rest, [&] { return service.stops; })) {
            return;
        }
        lock.unlock();
        RefreshScreens();
        lock.lock();
    }
}

void StopRefresher() {
    Service& service = GetService();
    {
        const std::lock_guard lock(service.mutex);
        service.stops = true;
    }
    service.wake.notify_one();
    if (service.refresher.joinable()) {
        service.refresher.join();
    }
    service.stops = false;
}

// False when it has no place in the queue.
bool PutInterrupt(InterruptQueue& queue, GraphicsInterrupt interrupt) {
    constexpr unsigned kMostWithRefresh = 32;
    constexpr unsigned kFull = 1 << 16;
    const bool isRefresh = interrupt == kTopRefreshInterrupt || interrupt == kTouchRefreshInterrupt;
    std::atomic<unsigned>& head = GetHead(queue.head);
    unsigned old = head;
    while (true) {
        const unsigned count = GetByte(old, 1);
        if (isRefresh && GetByte(old, 3) & 1) {
            return false;
        }
        if (isRefresh && count >= kMostWithRefresh) {
            GetHead(interrupt == kTopRefreshInterrupt ? queue.missedTop : queue.missedTouch)++;
            return false;
        }
        const bool isFull = count >= kInterruptSlots;
        if (!isFull) {
            // The program does not read it before it is counted.
            queue.slots[(GetByte(old, 0) + count) % kInterruptSlots] = static_cast<unsigned char>(interrupt);
        }
        if (head.compare_exchange_weak(old, isFull ? old | kFull : old + (1 << 8))) {
            return !isFull;
        }
    }
}

// Takes the picture the program has given a screen since the last time, if there is one.
bool TakePicture(ScreenPictures& pictures, ScreenPicture* picture) {
    std::atomic<unsigned>& head = GetHead(pictures.head);
    unsigned old = head;
    do {
        if (GetByte(old, 1) == 0) {
            return false;
        }
        *picture = pictures.pictures[GetByte(old, 0) & 1];
    } while (!head.compare_exchange_weak(old, old & ~0xFF00u));
    return true;
}

} // namespace

GraphicsQueues& Graphics::GetQueues() {
    return GetService().queues;
}

bool Graphics::HasRight() {
    Service& service = GetService();
    const std::lock_guard lock(service.mutex);
    return service.hasRight;
}

void Graphics::SendInterrupt(GraphicsInterrupt interrupt) {
    Service& service = GetService();
    Handle event = 0;
    {
        const std::lock_guard lock(service.mutex);
        if (service.event && PutInterrupt(service.queues.interrupts[0], interrupt)) {
            event = service.event;
        }
    }
    if (event) {
        SignalEvent(event);
    }
}

void Graphics::RefreshScreens() {
    Service& service = GetService();
    for (int screen = 0; screen < 2; screen++) {
        ScreenPicture picture;
        std::unique_lock lock(service.mutex);
        const bool isNew = service.hasRight && TakePicture(service.queues.screens[0][screen], &picture);
        lock.unlock();
        if (isNew) {
            ShowPicture(screen, picture);
        }
        SendInterrupt(screen == 0 ? kTopRefreshInterrupt : kTouchRefreshInterrupt);
    }
}

int gspInit() {
    return Answer(kSuccess);
}

int GSPGPU_AcquireRight(unsigned char) {
    Service& service = GetService();
    const std::lock_guard lock(service.mutex);
    return Answer(std::exchange(service.hasRight, true) ? kHasRightAlready : kSuccess);
}

int GSPGPU_ReleaseRight() {
    Service& service = GetService();
    const std::lock_guard lock(service.mutex);
    service.hasRight = false;
    return Answer(kSuccess);
}

int GSPGPU_RegisterInterruptRelayQueue(Handle event, unsigned, Handle* memory, unsigned char* place) {
    Service& service = GetService();
    SetEvent(0); // so that nobody fills the queue meanwhile
    InterruptQueue& queue = service.queues.interrupts[0];
    GetHead(queue.head) = queue.missedTop = queue.missedTouch = 0;
    SetEvent(CopyHandle(event));
    *memory = NewSharedMemory(&service.queues, sizeof(service.queues));
    *place = 0;
    if (!service.refresher.joinable() && !IsClockManual()) {
        service.refresher = std::thread(RunRefresher);
    }
    return std::exchange(service.wasRegistered, true) ? Answer(kSuccess) : kFirstRegistration;
}

int GSPGPU_UnregisterInterruptRelayQueue() {
    StopRefresher();
    SetEvent(0);
    return Answer(kSuccess);
}

int GSPGPU_WriteHWRegs(unsigned address, const unsigned* data, unsigned char size) {
    return WriteRegisters(address, data, size, nullptr);
}

int GSPGPU_WriteHWRegsWithMask(unsigned address, const unsigned* data, unsigned char size, const unsigned* mask,
                               unsigned char) {
    return WriteRegisters(address, data, size, mask);
}

int GSPGPU_ReadHWRegs(unsigned address, unsigned* data, unsigned char size) {
    Service& service = GetService();
    const std::lock_guard lock(service.mutex);
    const Result result = CheckRegisters(service, address, size);
    for (unsigned i = 0; result == kSuccess && i < size / 4; i++) {
        const auto found = service.registers.find(address + i * 4);
        data[i] = found == service.registers.end() ? 0 : found->second;
    }
    return Answer(result);
}

int GSPGPU_FlushDataCache(const void* address, unsigned size) {
    const unsigned programAddress = GetProgramAddress(address);
    if (!GetProgramMemory(programAddress, size)) {
        return Answer(kNotInMemory);
    }
    const std::lock_guard lock(GetChipMutex());
    FlushGraphicsMemory(GetChipAddress(programAddress), size);
    return Answer(kSuccess);
}

int GSPGPU_SetLcdForceBlack(unsigned char isBlack) {
    SetScreensBlack(isBlack);
    return Answer(kSuccess);
}

int GSPGPU_ImportDisplayCaptureInfo(GSPGPU_CaptureInfo* info) {
    for (int screen = 0; screen < 2; screen++) {
        ScreenPictures& pictures = GetQueues().screens[0][screen];
        const ScreenPicture& picture = pictures.pictures[GetByte(GetHead(pictures.head), 0) & 1];
        info->screens[screen] = {picture.leftAddress, picture.rightAddress, picture.format, picture.rowSize};
    }
    return Answer(kSuccess);
}

int GSPGPU_SaveVramSysArea() {
    return Answer(kSuccess);
}

int GSPGPU_RestoreVramSysArea() {
    return Answer(kSuccess);
}

int GSPGPU_SetInternalPriorities(unsigned priority, unsigned priorityWithRight) {
    const bool isPossible =
        priority >= 0x10 && priority <= 0x3F && priorityWithRight >= 0x11 && priorityWithRight <= 0x3F;
    return Answer(isPossible ? kSuccess : kNoSuchPriority);
}

} // namespace Imamura
