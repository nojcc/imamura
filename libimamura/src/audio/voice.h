// One of the 24 voices of the 3DS's sound chip: plays samples from the memory the program and the chips share.
#pragma once

#include <optional>

#include "audio/filter.h"
#include "audio/resampler.h"
#include "audio/samples.h"
#include "imamura/sound_memory.h"

namespace Imamura::Sound {

struct Buffer {
    unsigned address = 0; // the lowest two bits are ignored
    unsigned length = 0; // in samples
    std::optional<AdpcmState> state; // that it starts with, and loops with
    bool loops = false;
    unsigned short id = 0; // the program's name for it
};

struct VoiceStatus {
    bool isOn;
    bool hasNewId; // it went on to a buffer of the queue or came to the end since the last status
    unsigned position; // of the next sample to read
    unsigned short id; // of the buffer it plays; 0 when there is none
    unsigned short lastId; // of the last buffer before it came to the end
};

// Settings made between two blocks are used from the next one on.
class Voice {
  public:
    static constexpr int kQueueLength = 4;

    void SetOn(bool newIsOn) { isOn = newIsOn; }
    // Also for the buffer it plays
    void SetFormat(Encoding newEncoding, int newChannels);
    void SetCoefficients(const short* numbers);
    void SetRate(float rate) { step = ToStep(rate); }
    void SetInterpolation(Interpolation kind, const Curve* newCurve);
    // One volume for each channel of a mix, from 0 to 2
    void SetVolumes(int mix, const float* volumes);
    void ChooseFilters(bool newHasLowPass, bool newHasTwoPole);
    void SetLowPass(short input, short last) { lowPass.Set(input, last); }
    void SetTwoPole(const TwoPole::Numbers& numbers) { twoPole.Set(numbers); }

    // Takes the place of the buffer it plays and of the queue. Without a position it goes on from where it was. The
    // volume of a voice that plays changes over one block. One that starts has its full volume at once, or with fadesIn
    // changes from the volume it last had.
    void Start(const Buffer& buffer, std::optional<unsigned> position, bool newFadesIn);
    // The four places of the queue are played in turn. Clearing it begins with the first again.
    void Queue(int place, const Buffer& buffer) { queue[place] = buffer; }
    void ClearQueue();
    // For the buffer it plays, if this is its id.
    void ChangeBuffer(unsigned short id, unsigned length, bool loops);
    // Stops, and forgets the queue and the samples before. All settings stay.
    void Reset();

    // Adds one block to each of the mixes.
    void Play(Mix* mixes);
    // Goes on to what comes after the block. Call it after the settings for the next block.
    VoiceStatus Finish();

  private:
    Sample Read();
    bool GoOn();
    void Open(const Buffer& buffer);
    void Find();
    void UseState(const AdpcmState& state);
    void AddTo(Mix& mix, const Sample* samples, const unsigned short* from, const unsigned short* to) const;

    bool isOn = false;
    bool wasOn = false;
    bool fadesIn = false;
    bool hasNewId = false;
    Encoding encoding = Encoding::kPcm8;
    int channels = 1;
    short coefficients[16] = {};

    Buffer current;
    const unsigned char* bytes = nullptr; // null when the current buffer is not in memory
    bool isFromQueue = false;
    unsigned position = 0;
    unsigned short id = 0;
    unsigned short lastId = 0;
    std::optional<Buffer> queue[kQueueLength];
    int nextPlace = 0;
    AdpcmState adpcm;

    unsigned step = kOneSample;
    Interpolation interpolation = Interpolation::kCurve;
    const Curve* curve = nullptr;
    Resampler resampler;

    bool hasLowPass = false;
    bool hasTwoPole = false;
    LowPass lowPass;
    TwoPole twoPole;

    // With 15 bits after the point: as they are set, and as they were at the end of the last block
    unsigned short volumes[kMixCount][kChannelCount] = {};
    unsigned short playedVolumes[kMixCount][kChannelCount] = {};
};

} // namespace Imamura::Sound
