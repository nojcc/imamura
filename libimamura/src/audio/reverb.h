// A reverb: an early echo, and later ones from two repeating delays that are spread by a third.
#pragma once

#include <cstddef>
#include <vector>

#include "imamura/voices.h"

namespace Imamura::Sound {

class Reverb {
  public:
    // The settings have to be in range.
    explicit Reverb(const ReverbSettings& settings);

    static bool IsInRange(const ReverbSettings& settings);

    // Replaces one block of each side.
    void Run(float* left, float* right);

  private:
    // Gives back what was put into it so many samples ago.
    class Delay {
      public:
        explicit Delay(std::size_t length) : samples(length) {}
        float Get() const { return samples[place]; }
        void Put(float sample) {
            samples[place] = sample;
            place = place + 1 == samples.size() ? 0 : place + 1;
        }

      private:
        std::vector<float> samples;
        std::size_t place = 0;
    };
    struct Side {
        Delay early;
        Delay late;
        Delay repeats[2];
        Delay spreads;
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

} // namespace Imamura::Sound
