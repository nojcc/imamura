// The memory the 3DS's sound chip shares with the program. There are two regions with the same content: the program
// writes to one while the chip works with the other. imamura/sound_requests.h has the requests that lead to it.
#ifndef IMAMURA_SOUND_MEMORY_H
#define IMAMURA_SOUND_MEMORY_H

#include "imamura/audio.h"

namespace Imamura::Sound {

constexpr int kVoiceCount = 24;

enum Channel { kFrontLeft, kFrontRight, kRearLeft, kRearRight, kChannelCount };

// One block of sound on its way through the chip.
struct Mix {
    int channels[kChannelCount][kSoundBlockLength];
};

// The first mix is what is heard. The other two go through an effect first.
constexpr int kBusCount = 2;
constexpr int kMixCount = 1 + kBusCount;

// The chip keeps the higher half of a number first.
struct SwappedInt {
    unsigned short high;
    unsigned short low;

    operator unsigned() const { return static_cast<unsigned>(high) << 16 | low; }
    SwappedInt& operator=(unsigned value) {
        high = static_cast<unsigned short>(value >> 16);
        low = static_cast<unsigned short>(value);
        return *this;
    }
};

struct QueuedBuffer {
    SwappedInt address;
    SwappedInt length;
    unsigned short firstByte;
    short last;
    short beforeLast;
    unsigned char hasState;
    unsigned char loops;
    unsigned short id;
    unsigned short unused;
};
static_assert(sizeof(QueuedBuffer) == 20);

// What the program sets for a voice. Only what changes names is read.
struct VoiceRecord {
    enum Change : unsigned {
        kFormat = 1 << 0,
        kChannels = 1 << 1,
        kCoefficients = 1 << 2,
        kSameBuffer = 1 << 3,
        kNoQueue = 1 << 4,
        kOn = 1 << 16,
        kInterpolation = 1 << 17,
        kRate = 1 << 18,
        kQueue = 1 << 19,
        kPosition = 1 << 21,
        kFilters = 1 << 22,
        kLowPass = 1 << 23,
        kTwoPole = 1 << 24,
        kVolumes = 1 << 25, // then one for each of the other mixes
        kSyncCount = 1 << 28,
        kReset = 1 << 29,
        kNewBuffer = 1 << 30
    };
    unsigned changes;
    float volumes[kMixCount][kChannelCount];
    float rate;
    unsigned char interpolation;
    unsigned char curve;
    unsigned short filters; // 1 for the low-pass, 2 for the other
    short lowPass[2];
    short twoPole[5]; // played before the last, played last, before the last, last, this one
    unsigned short queued; // a bit for each place that has a new buffer
    QueuedBuffer queue[4];
    SwappedInt unknown;
    unsigned char isOn;
    unsigned char unused;
    unsigned short syncCount;
    SwappedInt position;
    SwappedInt unused2;
    SwappedInt address;
    SwappedInt length;
    unsigned short form; // the channels in the lowest two bits, then two for the kind of samples, then 0x20 to fade in
    unsigned short firstByte;
    short last;
    short beforeLast;
    unsigned short bufferFlags; // 1 when it has a state, 2 when it loops
    unsigned short id;
};
static_assert(sizeof(VoiceRecord) == 192);

struct StatusRecord {
    unsigned char isOn;
    unsigned char hasNewId;
    unsigned short syncCount;
    SwappedInt position;
    unsigned short id;
    unsigned short lastId;
};
static_assert(sizeof(StatusRecord) == 12);

struct ReverbRecord {
    enum Change : unsigned short { kOn = 1 << 0, kSettings = 1 << 2 };
    unsigned short changes;
    unsigned short isOn;
    unsigned short unused;
    unsigned short channels;
    SwappedInt addresses[5]; // memory for the delays, which the library does not need
    unsigned short earlyLength;
    unsigned short lateLength;
    unsigned short loopLengths[2];
    unsigned short spreadLength;
    short earlyVolume;
    short lateVolume;
    short spread;
    short loopVolumes[2];
    short lowPassInput;
    short lowPassLast;
};
static_assert(sizeof(ReverbRecord) == 52);

// What the program sets for the mixer.
struct MixerRecord {
    enum Change : unsigned {
        kBus = 1 << 8, // for the first bus, as the next three
        kDelay = 1 << 10,
        kReverb = 1 << 12,
        kVolume = 1 << 16,
        kReturnVolume = 1 << 24,
        kOutput = 1 << 26,
        kClipping = 1 << 27,
        kRearVolume = 1u << 31
    };
    unsigned changes;
    float volume;
    float returnVolumes[kBusCount];
    unsigned short unused[3];
    unsigned short output; // 0 for mono, 1 for stereo, 2 for surround
    unsigned short clipping; // 0 for none that is soft
    unsigned short unused2[4];
    unsigned short rearVolume;
    unsigned short frontBypass[kBusCount]; // only counts with surround
    unsigned short isBusOn[kBusCount];
    unsigned short delays[kBusCount][10]; // what changed, then whether it is on
    ReverbRecord reverbs[kBusCount];
    unsigned short unused3[4];
};
static_assert(sizeof(MixerRecord) == 196);

struct Region {
    unsigned char unused[0x800];
    unsigned short chipStatus[16];
    unsigned short debug[0x130];
    short heard[kSoundBlockLength][2];
    StatusRecord statuses[kVoiceCount];
    unsigned short compressor[0xD20];
    MixerRecord mixer;
    Mix buses[kBusCount];
    VoiceRecord voices[kVoiceCount];
    short coefficients[kVoiceCount][16];
    unsigned short surround[5][0x100]; // five blocks that are not read
    unsigned short unused2[0x11ED];
    unsigned short count; // of the blocks. The region with the higher one is the program's latest
};
static_assert(sizeof(Region) == 0x8000);

} // namespace Imamura::Sound

#endif
