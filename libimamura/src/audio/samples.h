// Reads the three kinds of samples the 3DS's sound chip plays, one at a time.
#pragma once

namespace Imamura::Sound {

struct Sample {
    short left;
    short right;

    bool operator==(const Sample&) const = default;
};

// In the order of the chip's own numbers for them.
enum class Encoding { kPcm8, kPcm16, kAdpcm };

// ADPCM keeps 14 samples in 8 bytes. Each is a small number that is added to a guess made from the two samples before
// it.
constexpr unsigned kAdpcmGroupSize = 8;
constexpr unsigned kAdpcmGroupLength = 14;

struct AdpcmState {
    short last = 0;
    short beforeLast = 0;

    bool operator==(const AdpcmState&) const = default;
};

// How many bytes of memory the samples up to a position take, with the rest of its ADPCM group.
unsigned long long GetEncodedSize(Encoding encoding, int channels, unsigned long long length);

// The sample at a position. One channel is played on both sides. PCM may have two, a left and a right sample in turn.
Sample ReadPcm(Encoding encoding, int channels, const unsigned char* bytes, unsigned position);

// The 16 coefficients are 8 pairs, with 11 bits after the point. The state is that of the two samples before, and is
// moved on.
short ReadAdpcm(const short* coefficients, const unsigned char* bytes, unsigned position, AdpcmState& state);

} // namespace Imamura::Sound
