// One block of sound on its way through the 3DS's sound chip.
#pragma once

#include "imamura/audio.h"

namespace Imamura::Sound {

enum Channel { kFrontLeft, kFrontRight, kRearLeft, kRearRight, kChannelCount };

// The memory the chip shares with the program has its blocks in this form as well.
struct Mix {
    int channels[kChannelCount][kSoundBlockLength];
};

// The first mix is what is heard. The other two go through an effect first.
constexpr int kBusCount = 2;
constexpr int kMixCount = 1 + kBusCount;

} // namespace Imamura::Sound
