#include "imamura/graphics_requests.h"

#include <cstddef>
#include <map>
#include <mutex>
#include <utility>

#include "graphics/service.h"
#include "imamura/graphics.h"
#include "imamura/memory.h"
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

} // namespace

GraphicsQueues& Graphics::GetQueues() {
    return GetService().queues;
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
    return std::exchange(service.wasRegistered, true) ? Answer(kSuccess) : kFirstRegistration;
}

int GSPGPU_UnregisterInterruptRelayQueue() {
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
