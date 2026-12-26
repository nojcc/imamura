#include "audio/reverb.h"

#include <algorithm>
#include <cmath>

namespace Imamura::Sound {
namespace {

constexpr unsigned kUsualDelays[3] = {3040, 3680, 2080};
constexpr float kMostDamping = 0.95f;

// Longer ones make no sense and would take too much memory.
constexpr unsigned kLongestTime = 10000;
constexpr unsigned kLongestDelay = kSoundRate;

const unsigned* GetDelays(const ReverbSettings& settings) {
    return settings.delays ? settings.delays : kUsualDelays;
}

std::size_t GetLength(unsigned milliseconds) {
    return std::max<std::size_t>(std::size_t{milliseconds} * kSoundRate / 1000, 1);
}

// A delay that repeats this much of itself is 60 dB quieter, a thousandth, after the time.
float GetGain(unsigned length, unsigned milliseconds) {
    const double seconds = std::max(milliseconds, 1u) / 1000.0;
    return static_cast<float>(std::pow(10, -3.0 * length / (seconds * kSoundRate)));
}

} // namespace

bool Reverb::IsInRange(const ReverbSettings& settings) {
    const auto isPart = [](float number) { return number >= 0 && number <= 1; };
    const unsigned* delays = GetDelays(settings);
    return settings.earlyTime <= kLongestTime && settings.lateTime <= kLongestTime && isPart(settings.density) &&
           isPart(settings.damping) && isPart(settings.earlyVolume) && isPart(settings.lateVolume) &&
           std::all_of(delays, delays + 3, [](unsigned delay) { return delay > 0 && delay <= kLongestDelay; });
}

Reverb::Reverb(const ReverbSettings& settings)
    : sides{{Delay(GetLength(settings.earlyTime)), Delay(GetLength(settings.lateTime)),
             {Delay(GetDelays(settings)[0]), Delay(GetDelays(settings)[1])}, Delay(GetDelays(settings)[2])},
            {Delay(GetLength(settings.earlyTime)), Delay(GetLength(settings.lateTime)),
             {Delay(GetDelays(settings)[0]), Delay(GetDelays(settings)[1])}, Delay(GetDelays(settings)[2])}},
      gains{GetGain(GetDelays(settings)[0], settings.decayTime), GetGain(GetDelays(settings)[1], settings.decayTime)},
      density(settings.density), earlyVolume(settings.earlyVolume), lateVolume(settings.lateVolume) {
    const float damping = std::min(settings.damping, kMostDamping);
    const float sign = settings.dampsLow ? -1.0f : 1.0f;
    passes = sign * (1 - damping);
    keeps = sign * damping;
}

float Reverb::RunSample(Side& side, float sample) const {
    const float early = side.early.Get();
    side.early.Put(sample);
    const float late = side.late.Get();
    side.late.Put(sample);

    float echoes[2];
    for (int i = 0; i < 2; i++) {
        echoes[i] = side.repeats[i].Get();
        side.repeats[i].Put(late + gains[i] * echoes[i]);
    }

    // Lets all tones through equally loud, but each at another time.
    const float spread = side.spreads.Get();
    const float added = echoes[0] - echoes[1] + density * spread;
    side.spreads.Put(added);

    side.damped = passes * (spread - density * added) + keeps * side.damped;
    return earlyVolume * early + lateVolume * side.damped;
}

void Reverb::Run(float* left, float* right) {
    for (int i = 0; i < kSoundBlockLength; i++) {
        left[i] = RunSample(sides[0], left[i]);
        right[i] = RunSample(sides[1], right[i]);
    }
}

} // namespace Imamura::Sound
