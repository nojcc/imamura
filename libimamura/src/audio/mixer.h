// Puts the mixes of all voices together, as the 3DS's sound chip does, in plain stereo.
#pragma once

#include "imamura/sound_memory.h"

namespace Imamura::Sound {

class Mixer {
  public:
    // From 0 to 1
    void SetVolume(float newVolume);
    void SetReturnVolume(int bus, float newVolume);
    // While a bus is on, the program makes its effect.
    void TurnBus(int bus, bool newIsOn) { isBusOn[bus] = newIsOn; }
    void SetMono(bool newIsMono) { isMono = newIsMono; }

    // Makes one block from the front channels of the voices' mixes. The rear ones, the chip's own reverb and its soft
    // clipping were removed and are to be written again. shared has what the program left for each bus, and then gets
    // what the voices sent to it.
    void Play(const Mix* mixes, Mix* shared, short* samples);

  private:
    int volume = 0;
    int returnVolumes[kBusCount] = {};
    bool isBusOn[kBusCount] = {};
    bool isMono = false;
};

} // namespace Imamura::Sound
