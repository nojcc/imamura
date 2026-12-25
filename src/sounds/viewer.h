// Shows what plays on the top screen and the list of streams on the touch screen.
#pragma once

#include <string>
#include <vector>

#include "imamura/input.h"
#include "sounds/player.h"
#include "sounds/playlist.h"

namespace Sounds {

class Viewer {
  public:
    // The list must have a stream. Both must outlive the viewer, which starts with playing the one at the index.
    Viewer(const Playlist& list, Player& player, int index);

    // Does what the buttons and the touch screen ask for, and shows the screens. Meant to be called once a frame.
    void RunFrame();

    int GetIndex() const { return index; }

  private:
    void ReadInput();
    bool IsAsked(unsigned int button) const;
    void Select(int newIndex);
    int GetFirstRow() const;
    void DrawTop();
    void DrawTouch();

    const Playlist& list;
    Player& player;
    int index = 0;
    std::string problem; // why the stream does not play

    Imamura::PadState pad{};
    int heldFrames[32] = {}; // by the number of the button's bit
    bool wasTouched = false;
    std::vector<unsigned char> top;
    std::vector<unsigned char> touch;
};

} // namespace Sounds
