// Sound output, in the form the 3DS's sound processor makes it: blocks of 160 stereo samples, 32728 samples a second.
#ifndef IMAMURA_AUDIO_H
#define IMAMURA_AUDIO_H

namespace Imamura {

const int kSoundRate = 32728;
const int kSoundBlockLength = 160;

// Fills one block: a left and a right sample, 160 times.
typedef void (*SoundSource)(short* samples, void* argument);

// Starts the sound. It is silent until there is a source or a test tone. False, with the reason on the error output,
// when there is no device to play it on.
bool OpenSound();
void CloseSound();

// Sets what makes the sound; null for silence. It is called on a thread of the host whenever the device needs another
// block, so it may not wait, or take a lock that another thread holds for long. Once this returns, the source before it
// is no longer in use. A source may not call this itself.
void SetSoundSource(SoundSource source, void* argument);

// Adds a quiet 440 Hz tone to whatever is playing.
void PlayTestTone(bool isOn);

// How many blocks have been made since the program started.
unsigned long long GetSoundBlockCount();

} // namespace Imamura

#endif
