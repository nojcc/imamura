// The requests a 3DS program sends to the sound service, which starts the sound chip and carries what is said to and by
// it. The names and the arguments are libctru's, except that an address the program is given is a pointer.
//
// Each returns the 3DS's result: 0 for success, or a number with the highest bit set.
//
// Sounds cannot be played for now. The chip's shared memory, and all that worked with it, was removed and is to be
// written again, so the functions that need it fail.
#ifndef IMAMURA_SOUND_REQUESTS_H
#define IMAMURA_SOUND_REQUESTS_H

#include "imamura/os.h"

namespace Imamura {

enum SoundInterrupt { kReplyInterrupt = 0, kPipeInterrupt = 2 };

int dspInit();

// The component is the chip's own program. Fails for now, and says so on the error output.
int DSP_LoadComponent(const void* component, unsigned int size, unsigned short programMask, unsigned short dataMask,
                      bool* isLoaded);
int DSP_UnloadComponent();

// The library keeps a handle of its own, and does not signal it for now. 0 takes the event back.
int DSP_RegisterInterruptEvents(Handle event, unsigned int interrupt, unsigned int channel);

// An event for the program to signal. The caller closes the handle.
int DSP_GetSemaphoreHandle(Handle* semaphore);

// These two have no effect.
int DSP_SetSemaphoreMask(unsigned short mask);
int DSP_SetSemaphore(unsigned short value);

int DSP_WriteProcessPipe(unsigned int channel, const void* buffer, unsigned int length);

int DSP_ReadPipeIfPossible(unsigned int channel, unsigned int peer, void* buffer, unsigned short length,
                           unsigned short* lengthRead);

// Always null for now.
int DSP_ConvertProcessAddressFromDspDram(unsigned int address, void** pointer);

int DSP_RecvDataIsReady(unsigned short number, bool* isReady);
int DSP_RecvData(unsigned short number, unsigned short* value);

// Nothing to do.
int DSP_FlushDataCache(const void* address, unsigned int size);

// Nothing to do either: what is played goes where the system sends it. The name is Azahar's.
int ForceHeadphoneOut(bool isForced);

} // namespace Imamura

#endif
