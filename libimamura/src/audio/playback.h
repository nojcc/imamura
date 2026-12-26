// What a voice does with its buffers: reads the samples, plays them faster or slower, filters them, and adds them to
// the mixes. The library's own; programs use imamura/voices.h.
#pragma once

#include <array>
#include <cstddef>
#include <deque>
#include <vector>

#include "audio/samples.h"
#include "imamura/voices.h"

namespace Imamura::Sound {

// What is heard, and the buses
constexpr int kMixCount = 1 + kBusCount;

// One block of sound. A sample of 32768 is as loud as can be, and louder ones fit.
struct Mix {
    float channels[kSoundChannelCount][kSoundBlockLength];
};

struct VoiceSettings {
    SampleFormat format = kPcm16;
    int channelCount = 1;
    std::array<short, 16> coefficients{};
    int rate = kSoundRate;
    float speed = 1;
    Interpolation interpolation = kCurve;
    float volume = 1;
    std::array<float, kMixCount * kSoundChannelCount> mix{1, 1};
    bool hasLowPass = false;
    float passes = 1; // the low-pass: how much of a sample it takes
    float keeps = 0;  // and how much of the one before stays
    bool hasFilter = false;
    FilterNumbers filter{};
};

// A program's buffer, as it was when the voice got it.
struct QueuedBuffer {
    explicit QueuedBuffer(SoundBuffer* buffer);

    SoundBuffer* buffer;
    const unsigned char* samples;
    unsigned length;
    bool loops;
    bool hasHistory;
    AdpcmState history;
    unsigned long long number = 0;
};

class Playback {
  public:
    // From the next block on. A voice that goes on after a pause gets louder during it, and a volume that changes does
    // so little by little.
    void SetSettings(const VoiceSettings& newSettings, bool newPlays);
    void Add(const QueuedBuffer& buffer);

    // Forgets the buffers. The next block begins where the last one ended and gets quiet, which avoids a click.
    void Clear();
    void AddTo(Mix (&mixes)[kMixCount], const short* curves);

    // Writes the states of the program's buffers.
    void UpdateStates();
    unsigned GetPosition() const { return window[1].isThere ? window[1].position : 0; }

  private:
    struct Entry {
        std::array<float, 2> sides{};
        bool isThere = false;
        unsigned position = 0;
        unsigned long long number = 0; // of the buffer it is from
    };
    struct FilterState {
        float inputs[2]{};
        float outputs[2]{};
        float low = 0;
    };

    Entry Read();
    void Fill();
    void Step(unsigned count);
    float Interpolate(int side, const short* curves) const;
    float Filter(int side, float sample);
    void FadeOut();

    VoiceSettings settings;
    bool plays = false;
    bool isFresh = true; // nothing was played since the voice got its first buffer

    std::deque<QueuedBuffer> queue; // from the one that is heard on
    std::size_t reading = 0;        // the one that is read, a little ahead of that
    unsigned readPosition = 0;      // in it
    std::vector<SoundBuffer*> done; // the program does not know yet
    unsigned long long added = 0;
    AdpcmState adpcm;

    // The sample before the one that is heard, that one, and the two after it
    std::array<Entry, 4> window;
    double place = 0; // from the second of them to the third
    FilterState filters[2];

    std::array<float, kMixCount * kSoundChannelCount> volumes{};
    std::array<float, kMixCount * kSoundChannelCount> last{}; // what each mix got from the last sample
    std::array<float, kMixCount * kSoundChannelCount> tail{}; // what still has to get quiet
};

} // namespace Imamura::Sound
