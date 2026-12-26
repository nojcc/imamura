// Plays sounds with 24 voices, in place of the driver of the 3DS's sound chip. A program takes voices, tells them how
// to play and gives them buffers of samples. Two buses let it send a part of a sound through an effect.
//
// Time passes in sound frames of kSoundBlockLength samples, 204.55 a second. A thread of the program does this for
// each:
//
//     WaitForSoundFrame();
//     ...               // changes voices, and moves on what it plays
//     UpdateSound();    // what was changed since the last one is heard from here on, all at the same moment
//
// Other threads of the program may use the voices too. None of the functions switches threads but WaitForSoundFrame.
// When the program is late, the voices go on as they are.
#ifndef IMAMURA_VOICES_H
#define IMAMURA_VOICES_H

#include "imamura/audio.h"

namespace Imamura {

const int kVoiceCount = 24;
const int kBusCount = 2;
const int kHighestVoicePriority = 0x7FFF;

// The numbers of the enums below are those of the 3DS's driver.

enum SoundChannel { kFrontLeft, kFrontRight, kRearLeft, kRearRight, kSoundChannelCount };

// Starts with no voice in use. Sound is heard if OpenSound opened a device. Does nothing when it has started already.
void StartVoices();

// Silence. All voices are given back, without a call to their owners.
void StopVoices();

// Returns when it is time for the next frame. The sound made before then lasts a little longer than the device needs.
// The clock takes the place of the device when there is none.
void WaitForSoundFrame();

void UpdateSound();

// Voices

struct Voice;

// Called when another sound needs the voice. It is no longer the owner's by then.
typedef void (*VoiceTaken)(Voice* voice, void* argument);

// Returns null when no voice is free and all have a higher priority. If none is free, the one with the lowest is taken
// from its owner; of several, the one that has had it for the longest time. One with the highest priority is never
// taken. A new voice is paused, and all its settings are as the comments below say.
Voice* TakeVoice(int priority, VoiceTaken taken, void* argument);
void GiveVoiceBack(Voice* voice);
void SetVoicePriority(Voice* voice, int priority);

// From 0 to 23
int GetVoiceNumber(const Voice* voice);
Voice* GetVoice(int number);

enum VoiceState { kVoicePlays, kVoiceStopped, kVoicePaused };

// Stopping gives up all buffers at once: the voice does not read them again. One that plays but has no buffer is
// silent, and goes on with the next one it gets.
void SetVoiceState(Voice* voice, VoiceState state);

// Buffers

enum SampleFormat { kPcm8, kPcm16, kAdpcm };

// What ADPCM needs to go on from a place: the first byte of the group the place is in, and the two samples before it.
struct AdpcmHistory {
    unsigned short firstByte;
    short last;
    short beforeLast;
};

enum BufferState : unsigned char { kBufferNew, kBufferWaits, kBufferPlays, kBufferDone };

// Belongs to the program, and must stay where it is, with its samples, until its state is kBufferDone.
struct SoundBuffer {
    const void* samples;
    unsigned int length;         // in samples of each channel
    const AdpcmHistory* history; // null to go on from the samples before. It is read by AddVoiceBuffer
    void* unused;                // the program's
    bool loops;                  // starts again at its end, until the voice is stopped
    BufferState state;           // written by the library
};

// Plays it after the ones the voice already has, without a gap.
void AddVoiceBuffer(Voice* voice, SoundBuffer* buffer);
void ClearVoiceBuffers(Voice* voice);

// How far the voice is in the buffer it plays, in samples, at the last UpdateSound.
unsigned int GetVoicePosition(const Voice* voice);

// Settings

void SetVoiceFormat(Voice* voice, SampleFormat format);      // kPcm16
void SetVoiceChannelCount(Voice* voice, int count);          // 1, or 2 for PCM: left and right in turn
void SetVoiceCoefficients(Voice* voice, const short* sixteen); // for ADPCM: 8 pairs, 11 bits after the point
void SetVoiceSampleRate(Voice* voice, int rate);             // kSoundRate, in samples a second
void SetVoiceSpeed(Voice* voice, float speed);               // 1. Higher is faster and higher in pitch

// What is heard between two samples: a curve through four, a line between two, or the first one.
enum Interpolation { kCurve, kLine, kNearest };
void SetVoiceInterpolation(Voice* voice, Interpolation interpolation); // kCurve

// The 3DS's own curves, for rates above 4/3 of the output's, up to that, and up to 1: 128 rows of 4 numbers for each,
// with 15 bits after the point. They are in the 3DS program, which the library does not have. Null for the library's
// own curve. The numbers must stay where they are.
void SetSoundCurves(const short* numbers);

// All three are multiplied. 12 numbers: how much of the voice goes to each SoundChannel of what is heard, of the first
// bus and of the second. A new voice has 1 for the first two of them.
void SetVoiceVolume(Voice* voice, float volume); // 1
void SetVoiceMix(Voice* voice, const float* twelve);

// Takes away what is above a frequency.
void TurnVoiceLowPass(Voice* voice, bool isOn); // off
void SetVoiceLowPass(Voice* voice, unsigned int frequency);

// y[n] = b0 x[n] + b1 x[n-1] + b2 x[n-2] + a1 y[n-1] + a2 y[n-2], with 14 bits after the point. It comes before the
// other filter.
struct FilterNumbers {
    short b0;
    short b1;
    short b2;
    short a1;
    short a2;
};
void TurnVoiceFilter(Voice* voice, bool isOn); // off
void SetVoiceFilter(Voice* voice, const FilterNumbers* numbers);

// All voices

enum SoundOutput { kMono, kStereo, kSurround };
void SetSoundOutput(SoundOutput output); // kStereo
SoundOutput GetSoundOutput();
void SetMainVolume(float volume); // 1

// Buses. What voices send there goes through the program's effect, then the library's, and is added to what is heard.

void SetBusVolume(int bus, float volume); // 1

// Changes the samples of the four SoundChannels in place. The numbers of 16-bit samples are whole here, and louder ones
// fit. Called by UpdateSound.
typedef void (*BusEffect)(int* const* channels, int count, void* argument);
void SetBusEffect(int bus, BusEffect effect, void* argument); // null for none
void GetBusEffect(int bus, BusEffect* effect, void** argument);

// Times are in milliseconds.
struct ReverbSettings {
    unsigned int earlyTime;     // until the first echo
    unsigned int decayTime;     // until the later ones are 60 dB quieter
    unsigned int lateTime;      // until the later ones begin
    float density;              // from 0 to 1: how much they are spread
    float damping;              // from 0 to 0.95: how much of the high tones they lose
    const unsigned int* delays; // three, in samples: two that repeat, and one that spreads. Null for the usual ones
    float earlyVolume;
    float lateVolume;
    bool dampsLow; // the low tones in place of the high ones
};
const ReverbSettings kUsualReverb = {60, 4000, 100, 0.5f, 0.4f, nullptr, 0.6f, 0.4f, false};

// One repeating delay
struct EchoSettings {
    unsigned int time; // in milliseconds, of which only whole blocks count, and one at least
    float repeats;     // from 0 to 1: how loud the next echo is. Each has the opposite sign of the one before
    float damping;     // from 0 to 0.95: how much of the high tones each loses
    bool hasRear;      // otherwise the rear channels stay as they are
};

// A bus has one of the two, which takes the place of the one before and starts from silence. False when a number is out
// of range.
bool StartReverb(int bus, const ReverbSettings* settings);
bool StartEcho(int bus, const EchoSettings* settings);
void StopReverbAndEcho(int bus);

} // namespace Imamura

#endif
