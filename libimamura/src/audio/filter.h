// The two filters every voice of the 3DS's sound chip has.
#pragma once

#include "audio/samples.h"

namespace Imamura::Sound {

// Takes away what is above a frequency. Both numbers have 15 bits after the point.
class LowPass {
  public:
    void Set(short newInput, short newLast) {
        input = newInput;
        last = newLast;
    }
    Sample Apply(Sample sample);

  private:
    int input = 1 << 15;
    int last = 0;
    Sample played = {};
};

// Shapes the sound with the two samples before, as they were and as they were played. The numbers have 14 bits after
// the point.
class TwoPole {
  public:
    struct Numbers {
        short input;
        short inputBefore[2]; // the last one and the one before it
        short playedBefore[2];
    };

    void Set(const Numbers& newNumbers) { numbers = newNumbers; }
    Sample Apply(Sample sample);

  private:
    struct Side {
        int input[2] = {};
        int played[2] = {}; // before they were limited to 16 bits
    };
    short Apply(Side& side, short sample) const;

    Numbers numbers = {1 << 14, {}, {}};
    Side left;
    Side right;
};

} // namespace Imamura::Sound
