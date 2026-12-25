// The reverb the 3DS's sound chip can put on what the voices send to a bus.
#pragma once

#include <vector>
#include "imamura/sound_memory.h"


namespace Imamura::Sound {

class Reverb {
  public:
    // The lengths are in blocks, and 0 is one as well. All other numbers have 7 bits after the point.
    struct Settings {
        int channels; // from the first on. The others stay as they are
        unsigned short earlyLength; // from the sound to its first reflection
        unsigned short lateLength; // and to the rest
        unsigned short loopLengths[2];
        unsigned short spreadLength;
        short earlyVolume;
        short lateVolume;
        short spread;
        short loopVolumes[2]; // how much is left after each time around
        short lowPassInput;
        short lowPassLast;
    };

    // Turning it off keeps what is in the delays, and on again goes on from there.
    void Turn(bool newIsOn) { isOn = newIsOn; }
    bool IsOn() const { return isOn; }
    // Empties the delays. More channels than there are is a mistake, and changes nothing.
    void Set(const Settings& newSettings);
    void Apply(Mix& mix);

  private:
    class Delay {
      public:
        void SetLength(unsigned blocks);
        // What was put in a whole length ago. Then something takes its place.
        int Get() const { return samples[place]; }
        void Put(int sample);

      private:
        std::vector<int> samples = std::vector<int>(kSoundBlockLength);
        std::size_t place = 0;
    };
    struct Side {
        Delay early;
        Delay late;
        Delay loops[2];
        Delay spread;
        int lowPass = 0;
    };
    int Apply(Side& side, int sample) const;

    bool isOn = false;
    Settings settings = {};
    Side sides[kChannelCount];
};

} // namespace Imamura::Sound
