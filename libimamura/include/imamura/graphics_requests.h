// The requests a 3DS program sends to the graphics service. The names and the arguments are libctru's, except that an
// address the program is given is a pointer.
//
// Each returns the 3DS's result: 0 or a small number for success, or a number with the highest bit set.
#ifndef IMAMURA_GRAPHICS_REQUESTS_H
#define IMAMURA_GRAPHICS_REQUESTS_H

#include "imamura/os.h"

namespace Imamura {

// The first registration returns this, and the program then sets up the graphics chip.
const int kFirstRegistration = 0x2A07;

int gspInit();

// Takes and gives back the right to use the chip. There is no other program, so nothing has to wait for it.
int GSPGPU_AcquireRight(unsigned char flags);
int GSPGPU_ReleaseRight();

// Signals the event whenever there is a new interrupt for the program, and gives it the shared memory, whose content is
// in graphics_queues.h, and its place there. GetSharedMemory has the pointer. The library keeps a handle of its own for
// the event, and the caller closes the one of the memory.
//
// Until the program unregisters, each screen is refreshed 59.83 times a second, on a thread of the host. That sends an
// interrupt, and shows the picture the program has left for the screen, if it has the right to use the chip.
int GSPGPU_RegisterInterruptRelayQueue(Handle event, unsigned int flags, Handle* memory, unsigned char* place);
int GSPGPU_UnregisterInterruptRelayQueue();

// The registers of the chip and the screens, by their distance from 0x1EB00000. They keep what is written, and nothing
// follows from it. The size is in bytes. With a mask, only the bits set there change.
int GSPGPU_WriteHWRegs(unsigned int address, const unsigned int* data, unsigned char size);
int GSPGPU_WriteHWRegsWithMask(unsigned int address, const unsigned int* data, unsigned char size,
                               const unsigned int* mask, unsigned char maskSize);
int GSPGPU_ReadHWRegs(unsigned int address, unsigned int* data, unsigned char size);

// Does the work in the shared memory, up to an item that stops it, before it returns. Each item sends its interrupt. A
// program calls this when it has put an item into an empty queue. Drawing needs OpenGraphics.
int GSPGPU_TriggerCmdReqQueue();

// Tells the chip that the program has changed graphics memory.
int GSPGPU_FlushDataCache(const void* address, unsigned int size);

int GSPGPU_SetLcdForceBlack(unsigned char isBlack);

// The pictures the program gave the screens last, the top one first
struct GSPGPU_CaptureInfo {
    struct {
        unsigned int leftAddress;
        unsigned int rightAddress;
        unsigned int format;
        unsigned int rowSize;
    } screens[2];
};
int GSPGPU_ImportDisplayCaptureInfo(GSPGPU_CaptureInfo* info);

// Nothing to do: no other program uses the video memory, and the service has no threads of its own.
int GSPGPU_SaveVramSysArea();
int GSPGPU_RestoreVramSysArea();
int GSPGPU_SetInternalPriorities(unsigned int priority, unsigned int priorityWithRight);

} // namespace Imamura

#endif
