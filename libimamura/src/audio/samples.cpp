#include "audio/samples.h"

#include <algorithm>

namespace Imamura::Sound {
namespace {

short Clamp(int value) {
    return static_cast<short>(std::clamp(value, -32768, 32767));
}

} // namespace

unsigned long long GetEncodedSize(Encoding encoding, int channels, unsigned long long length) {
    if (encoding == Encoding::kAdpcm) {
        return (length + kAdpcmGroupLength - 1) / kAdpcmGroupLength * kAdpcmGroupSize;
    }
    return length * static_cast<unsigned>(channels) * (encoding == Encoding::kPcm16 ? 2 : 1);
}

Sample ReadPcm(Encoding encoding, int channels, const unsigned char* bytes, unsigned position) {
    const auto read = [&](unsigned long long index) {
        // An 8-bit sample is the high half of a 16-bit one.
        const int value =
            encoding == Encoding::kPcm16 ? bytes[index * 2] | bytes[index * 2 + 1] << 8 : bytes[index] << 8;
        return static_cast<short>(value);
    };
    if (channels == 1) {
        const short value = read(position);
        return {value, value};
    }
    return {read(position * 2ull), read(position * 2ull + 1)};
}

short ReadAdpcm(const short* coefficients, const unsigned char* bytes, unsigned position, AdpcmState& state) {
    const unsigned char* group = bytes + position / kAdpcmGroupLength * kAdpcmGroupSize;
    const unsigned index = position % kAdpcmGroupLength;
    // The first byte of a group has the scale of its numbers and the pair of coefficients the guess is made with.
    const int scale = 1 << (group[0] & 0xF);
    const short* pair = coefficients + (group[0] >> 4 & 7) * 2;
    const int digits = index % 2 ? group[1 + index / 2] & 0xF : group[1 + index / 2] >> 4;
    const int number = digits < 8 ? digits : digits - 16;

    // Two products of 16-bit numbers and a third one as large need more than 32 bits.
    const long long guess =
        static_cast<long long>(pair[0]) * state.last + static_cast<long long>(pair[1]) * state.beforeLast;
    const long long sum = static_cast<long long>(number) * scale * 2048 + guess + 1024;
    state.beforeLast = state.last;
    state.last = Clamp(static_cast<int>(sum >> 11));
    return state.last;
}

} // namespace Imamura::Sound
