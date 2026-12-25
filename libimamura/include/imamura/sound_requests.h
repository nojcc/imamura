// The requests a 3DS program sends to the sound service, which starts the sound chip and carries what is said to and by
// it. The names and the arguments are libctru's, except that an address the program is given is a pointer.
//
// Each returns the 3DS's result: 0 for success, or a number with the highest bit set.
//
// The chip runs on a thread of the host while a program for it is loaded. It keeps a few blocks of sound ahead of the
// device, or of the clock when no sound is open, and makes the next one when the program has signalled that it is done
// with the shared memory. A program that is late is not waited for: the voices go on without its changes.
#ifndef IMAMURA_SOUND_REQUESTS_H
#define IMAMURA_SOUND_REQUESTS_H

#include "imamura/os.h"

namespace Imamura {

enum SoundInterrupt { kReplyInterrupt = 0, kPipeInterrupt = 2 };

int dspInit();

// The component is the chip's own program. It is not run: only the numbers for playing samples at another speed are
// taken from it. It takes the place of any source that was set with SetSoundSource.
int DSP_LoadComponent(const void* component, unsigned int size, unsigned short programMask, unsigned short dataMask,
                      bool* isLoaded);
int DSP_UnloadComponent();

// Signals the event whenever there is something in the pipe or a block was made: kPipeInterrupt, channel 2. The end of
// a command to stop or sleep is kReplyInterrupt, channel 0. The library keeps a handle of its own. 0 takes the event
// back. An event that a block signalled is cleared once the program is done with the shared memory.
int DSP_RegisterInterruptEvents(Handle event, unsigned int interrupt, unsigned int channel);

// An event for the program to signal when it is done with the shared memory. The caller closes the handle.
int DSP_GetSemaphoreHandle(Handle* semaphore);

// These two have no effect: the chip looks at nothing but the event above.
int DSP_SetSemaphoreMask(unsigned short mask);
int DSP_SetSemaphore(unsigned short value);

int DSP_WriteProcessPipe(unsigned int channel, const void* buffer, unsigned int length);

// Reads all of the bytes, or none when there are fewer.
int DSP_ReadPipeIfPossible(unsigned int channel, unsigned int peer, void* buffer, unsigned short length,
                           unsigned short* lengthRead);

// The shared memory at one of the chip's addresses, or null.
int DSP_ConvertProcessAddressFromDspDram(unsigned int address, void** pointer);

// Register 0 holds the reply to a command to stop or sleep: 1 once that is done.
int DSP_RecvDataIsReady(unsigned short number, bool* isReady);
int DSP_RecvData(unsigned short number, unsigned short* value);

// Nothing to do: the chip sees what the program writes.
int DSP_FlushDataCache(const void* address, unsigned int size);

// Nothing to do either: what is played goes where the system sends it. The name is Azahar's.
int ForceHeadphoneOut(bool isForced);

} // namespace Imamura

#endif
