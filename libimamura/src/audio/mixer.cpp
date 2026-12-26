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

short CutOff(long long sample) {
    return static_cast<short>(std::clamp(sample, -32768ll, 32767ll));
}

} // namespace

void Mixer::SetVolume(float newVolume) {
    volume = ToVolume(newVolume);
}

void Mixer::SetReturnVolume(int bus, float newVolume) {
    returnVolumes[bus] = ToVolume(newVolume);
}

void Mixer::Play(const Mix* mixes, Mix* shared, short* samples) {
    long long sums[2][kSoundBlockLength] = {};
    const auto add = [&](const Mix& mix, int mixVolume) {
        for (int channel : {kFrontLeft, kFrontRight}) {
            for (int i = 0; i < kSoundBlockLength; i++) {
                sums[channel][i] += Scale(mix.channels[channel][i], mixVolume);
            }
        }
    };
    add(mixes[0], 1 << 15);
    for (int bus = 0; bus < kBusCount; bus++) {
        if (isBusOn[bus]) {
            add(shared[bus], returnVolumes[bus]);
        }
        shared[bus] = mixes[1 + bus];
    }
    for (int i = 0; i < kSoundBlockLength; i++) {
        if (isMono) {
            sums[0][i] = sums[1][i] = (sums[0][i] + sums[1][i]) >> 1;
        }
        for (int side = 0; side < 2; side++) {
            samples[i * 2 + side] = CutOff(Scale(sums[side][i], volume));
        }
    }
}

} // namespace Imamura::Sound
