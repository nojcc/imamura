#include "audio/reverb.h"

#include <algorithm>

namespace Imamura::Sound {
namespace {

// About 10 seconds. The chip has no limit but the program's memory.
constexpr unsigned kLongest = 2048;

// The chip counts in 32 bits, and what is too large begins again at the other end.
int Keep(long long value) {
    return static_cast<int>(static_cast<unsigned>(value));
}

long long Multiply(int sample, short number) {
    return static_cast<long long>(sample) * number;
}

int Round(long long value) {
    return Keep((value + 64) >> 7);
}

} // namespace

void Reverb::Delay::SetLength(unsigned blocks) {
    samples.assign(std::clamp(blocks, 1u, kLongest) * kSoundBlockLength, 0);
    place = 0;
}

void Reverb::Delay::Put(int sample) {
    samples[place] = sample;
    place = (place + 1) % samples.size();
}

void Reverb::Set(const Settings& newSettings) {
    if (newSettings.channels < 0 || newSettings.channels > kChannelCount) {
        return;
    }
    settings = newSettings;
    for (Side& side : sides) {
        side.early.SetLength(settings.earlyLength);
        side.late.SetLength(settings.lateLength);
        side.loops[0].SetLength(settings.loopLengths[0]);
        side.loops[1].SetLength(settings.loopLengths[1]);
        side.spread.SetLength(settings.spreadLength);
        side.lowPass = 0;
    }
}

int Reverb::Apply(Side& side, int sample) const {
    const int early = side.early.Get();
    side.early.Put(sample);
    const int late = side.late.Get();
    side.late.Put(sample);

    // Two loops of different lengths, one of them the other way round, so that their echoes do not fall together
    int echoes[2];
    for (int i = 0; i < 2; i++) {
        echoes[i] = side.loops[i].Get();
        side.loops[i].Put(Keep(static_cast<long long>(late) + Round(Multiply(echoes[i], settings.loopVolumes[i]))));
    }

    // Spreads each echo over time without changing how loud any tone is
    const int spread = side.spread.Get();
    const int put = Keep(static_cast<long long>(echoes[0]) - echoes[1] + Round(Multiply(spread, settings.spread)));
    side.spread.Put(put);
    const int dense = Keep(static_cast<long long>(spread) - Round(Multiply(put, settings.spread)));

    const long long mixed = Multiply(dense, settings.lowPassInput) + Multiply(side.lowPass, settings.lowPassLast);
    side.lowPass = Keep(mixed + 64) >> 7;
    return Round(Multiply(side.lowPass, settings.lateVolume) + Keep(Multiply(early, settings.earlyVolume)));
}

void Reverb::Apply(Mix& mix) {
    for (int channel = 0; isOn && channel < settings.channels; channel++) {
        for (int& sample : mix.channels[channel]) {
            sample = Apply(sides[channel], sample);
        }
    }
}

} // namespace Imamura::Sound
