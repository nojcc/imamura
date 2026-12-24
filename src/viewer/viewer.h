// Shows one texture of a collection: the texture on the top screen, what is known about it on the touch screen.
#pragma once

#include <string>
#include <vector>

#include "imamura/input.h"
#include "viewer/collection.h"

namespace Textures {

class Viewer {
  public:
    // The collection must have a texture, and outlive the viewer.
    Viewer(Collection& collection, int index);

    // Does what the buttons and the touch screen ask for, and shows the screens. Meant to be called once a frame.
    void RunFrame();

  private:
    enum Mode { kColorWithAlpha, kColorAlone, kAlphaAlone, kModeCount };
    struct Area {
        int x;
        int y;
        int width;
        int height;
    };

    void ReadInput();
    bool IsAsked(unsigned int button) const;
    void Select(int newIndex);
    void SelectFile(int change);
    void SelectLevel(int newLevel);
    void KeepOnScreen();
    int GetLeft() const;
    int GetTop() const;
    Area GetOverview() const;
    void DrawTop();
    void DrawTouch();

    Collection& collection;
    int index = 0;
    int level = 0;
    Mode mode = kColorWithAlpha;

    // The level that is shown, and the pixel of it in the middle of the screen
    int width = 0;
    int height = 0;
    std::vector<unsigned char> pixels;
    int scale = 1;
    float centerX = 0;
    float centerY = 0;

    Imamura::PadState pad{};
    int heldFrames[32] = {}; // by the number of the button's bit
    std::vector<unsigned char> top;
    std::vector<unsigned char> touch;
};

} // namespace Textures
