#include "audio/mixer.h"

#include <algorithm>

namespace Imamura::Sound {
namespace {

int ToVolume(float volume) {
    return volume > 0 ? static_cast<int>(std::min(volume * 32768, 32767.0f)) : 0;
}

long long Scale(long long sample, int volume) {
    return sample * volume >> 15;
}

// The curve 1.5 u - 0.5 u^3 of two thirds of the sample. It is flat where it reaches the largest number, at one and a
// half times that.
short PressTogether(long long sample) {
    const long long u = std::clamp(sample * 2 / 3, -32768ll, 32767ll);
    return static_cast<short>(std::clamp((3 * u * (1ll << 30) - u * u * u) >> 31, -32768ll, 32767ll));
}

// The chip only keeps 24 bits before it cuts off, so far too loud a sound comes round to the other side.
short CutOff(long long sample) {
    const long long kept = ((sample + 0x800000) & 0xFFFFFF) - 0x800000;
    return static_cast<short>(std::clamp(kept, -32768ll, 32767ll));
}

} // namespace

void Mixer::SetVolume(float newVolume) {
    volume = ToVolume(newVolume);
}

void Mixer::SetReturnVolume(int bus, float newVolume) {
    returnVolumes[bus] = ToVolume(newVolume);
}

void Mixer::SetRearVolume(unsigned short newVolume) {
    rearVolume = newVolume == 0x8000 ? 0x8000 : static_cast<short>(newVolume);
}

void Mixer::Play(const Mix* mixes, Mix* shared, short* samples) {
    long long sums[2][kSoundBlockLength] = {};
    const auto add = [&](const Mix& mix, int mixVolume) {
        for (int channel = 0; channel < kChannelCount; channel++) {
            const bool isRear = channel >= kRearLeft;
            for (int i = 0; i < kSoundBlockLength; i++) {
                const long long sample = Scale(mix.channels[channel][i], mixVolume);
                sums[channel % 2][i] += isRear ? Scale(sample, rearVolume) : sample;
            }
        }
    };
    add(mixes[0], 1 << 15);
    for (int bus = 0; bus < kBusCount; bus++) {
        if (!isBusOn[bus] && !reverbs[bus].IsOn()) {
            shared[bus] = mixes[1 + bus];
            continue;
        }
        Mix heard = isBusOn[bus] ? shared[bus] : mixes[1 + bus];
        reverbs[bus].Apply(heard);
        add(heard, returnVolumes[bus]);
        shared[bus] = isBusOn[bus] ? mixes[1 + bus] : heard;
        if (!isBusOn[bus] && returnVolumes[bus]) { // the chip leaves the volume out when it is 0
            for (auto& channel : shared[bus].channels) {
                for (int& sample : channel) {
                    sample = static_cast<int>(Scale(sample, returnVolumes[bus]));
                }
            }
        }
    }
    for (int i = 0; i < kSoundBlockLength; i++) {
        if (isMono) {
            sums[0][i] = sums[1][i] = (sums[0][i] + sums[1][i]) >> 1;
        }
        for (int side = 0; side < 2; side++) {
            const long long sample = Scale(sums[side][i], volume);
            samples[i * 2 + side] = isSoft ? PressTogether(sample) : CutOff(sample);
        }
    }
}

} // namespace Imamura::Sound
