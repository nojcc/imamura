// The library's own effects for a bus. The reverb has an early echo, and later ones from two repeating delays that are
// spread by a third. The echo is one repeating delay.
#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "imamura/voices.h"

namespace Imamura::Sound {

// Gives back what was put into it so many samples ago.
class Line {
  public:
    explicit Line(std::size_t length) : samples(length) {}
    float Get() const { return samples[place]; }
    void Put(float sample) {
        samples[place] = sample;
        place = place + 1 == samples.size() ? 0 : place + 1;
    }

  private:
    std::vector<float> samples;
    std::size_t place = 0;
};

class Reverb {
  public:
    // The settings have to be in range.
    explicit Reverb(const ReverbSettings& settings);

    static bool IsInRange(const ReverbSettings& settings);

    // Replaces one block of each side.
    void Run(float* left, float* right);

  private:
    struct Side {
        Line early;
        Line late;
        Line repeats[2];
        Line spreads;
        float damped = 0;
    };

    float RunSample(Side& side, float sample) const;

    Side sides[2];
    float gains[2]; // of what the two delays repeat
    float density;
    float passes; // of the sample that comes in, for the damping
    float keeps;  // of the one that went out before
    float earlyVolume;
    float lateVolume;
};

class Echo {
  public:
    // The settings have to be in range.
    explicit Echo(const EchoSettings& settings);

    static bool IsInRange(const EchoSettings& settings);

    // Replaces one block of each channel it has.
    void Run(float (&channels)[kSoundChannelCount][kSoundBlockLength]);

  private:
    std::vector<Line> lines;
    std::array<float, kSoundChannelCount> damped{};
    float repeats;
    float keeps;
};

} // namespace Imamura::Sound
