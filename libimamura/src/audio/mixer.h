// Puts the mixes of all voices together, as the 3DS's sound chip does, in plain stereo.
#pragma once

#include "audio/reverb.h"
#include "imamura/sound_memory.h"

namespace Imamura::Sound {

class Mixer {
  public:
    // From 0 to 1
    void SetVolume(float newVolume);
    void SetReturnVolume(int bus, float newVolume);
    // While a bus is on, the program makes its effect.
    void TurnBus(int bus, bool newIsOn) { isBusOn[bus] = newIsOn; }
    // The chip's own effect. On a bus that is on, it comes after the program's.
    Reverb& GetReverb(int bus) { return reverbs[bus]; }
    void SetMono(bool newIsMono) { isMono = newIsMono; }
    // How much of the rear channels is added to the front ones, with 15 bits after the point. 0x8000 is all of it, and
    // what is above is negative.
    void SetRearVolume(unsigned short newVolume);
    // Loud sounds are pressed together and not cut off.
    void SetSoftClipping(bool newIsSoft) { isSoft = newIsSoft; }

    // Makes one block from the mixes of the voices. shared has what the program left for each bus, and then gets what
    // the voices sent to it. For a bus that is off and has a reverb, it gets what is heard of it.
    void Play(const Mix* mixes, Mix* shared, short* samples);

  private:
    int volume = 0;
    int returnVolumes[kBusCount] = {};
    bool isBusOn[kBusCount] = {};
    Reverb reverbs[kBusCount];
    bool isMono = false;
    int rearVolume = 0;
    bool isSoft = false;
};

} // namespace Imamura::Sound
