#include "imamura/graphics_requests.h"

#include <atomic>
#include <cstddef>
#include <cstdio>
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
    kRemoved = 0xFFFFFFFF, // not one of the 3DS's
};

struct Service {
    std::mutex mutex; // for all but the queues. No function that takes the scheduler's lock runs under it
    bool hasRight = false;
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

// What a program can ask of the graphics service was removed in part and is to be written again.
int Refuse(const char* request) {
    std::fprintf(stderr, "%s was removed from the library and does nothing\n", request);
    return Answer(kRemoved);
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

std::mutex& Graphics::GetChipMutex() {
    static std::mutex& mutex = *new std::mutex;
    return mutex;
}

bool Graphics::HasRight() {
    Service& service = GetService();
    const std::lock_guard lock(service.mutex);
    return service.hasRight;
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

int GSPGPU_RegisterInterruptRelayQueue(Handle, unsigned, Handle* memory, unsigned char* place) {
    *memory = 0;
    *place = 0;
    return Refuse("GSPGPU_RegisterInterruptRelayQueue");
}

int GSPGPU_UnregisterInterruptRelayQueue() {
    return Answer(kSuccess);
}

int GSPGPU_WriteHWRegs(unsigned, const unsigned*, unsigned char) {
    return Refuse("GSPGPU_WriteHWRegs");
}

int GSPGPU_WriteHWRegsWithMask(unsigned, const unsigned*, unsigned char, const unsigned*, unsigned char) {
    return Refuse("GSPGPU_WriteHWRegsWithMask");
}

int GSPGPU_ReadHWRegs(unsigned, unsigned*, unsigned char) {
    return Refuse("GSPGPU_ReadHWRegs");
}

int GSPGPU_TriggerCmdReqQueue() {
    return Refuse("GSPGPU_TriggerCmdReqQueue");
}

int GSPGPU_FlushDataCache(const void* address, unsigned size) {
    const unsigned programAddress = GetProgramAddress(address);
    if (!GetProgramMemory(programAddress, size)) {
        return Answer(kRemoved);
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

int GSPGPU_SetInternalPriorities(unsigned, unsigned) {
    return Refuse("GSPGPU_SetInternalPriorities");
}

} // namespace Imamura
