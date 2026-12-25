// Plays samples faster or slower than they were recorded, as the 3DS's sound chip does.
#pragma once

#include "audio/samples.h"

namespace Imamura::Sound {

// In the order of the chip's own numbers for them. A curve through four samples, a line between two, or neither.
enum class Interpolation { kCurve, kLine, kNone };

// For each of 128 places between two samples, how much of each of the four samples around it to take. There are 15 bits
// after the point. The chip's program has these numbers, so they are only there once a program was loaded.
constexpr int kCurvePlaces = 128;
struct Curve {
    short weights[kCurvePlaces][4];
};

// Samples of the recording for each one played, with 24 bits after the point.
constexpr unsigned kOneSample = 1u << 24;

// 0 stops the sound, and only a rate of exactly 0 gives it. Any other that is not above 1/160 sample, which is one a
// block, becomes that.
unsigned ToStep(float rate);

class Resampler {
  public:
    // Gives the next sample that is played. read() gives the next one of the recording, and is called as often as the
    // step asks for. What is played is two samples behind what was read.
    template <typename Read> Sample Next(unsigned step, Interpolation interpolation, const Curve* curve, Read&& read) {
        for (; place >= kOneSample; place -= kOneSample) {
            const Sample next = read(); // may call Replace
            window[0] = window[1];
            window[1] = window[2];
            window[2] = window[3];
            window[3] = next;
        }
        const Sample result = Interpolate(interpolation, curve);
        place += step;
        return result;
    }

    // Forgets the samples, and reads one before it plays the next.
    void Reset() {
        *this = {};
    }

    // Puts these in the place of the last two that were read.
    void Replace(short last, short beforeLast) {
        window[3] = {last, last};
        window[2] = {beforeLast, beforeLast};
    }

  private:
    Sample Interpolate(Interpolation interpolation, const Curve* curve) const;

    Sample window[4] = {}; // the last one is the newest
    unsigned long long place = kOneSample; // past window[1]; a whole sample or more is still to be read
};

} // namespace Imamura::Sound
