// Something for the graphics card to draw, for graphics_test.cpp. The library's drawing tests can't be used there,
// because the game's types clash with them.
#pragma once

// Ends the test as skipped when there is no graphics card.
void OpenCard();
void CloseCard();

// Writes a list, with its end, that fills the test's picture with one of a few colours. Its address is the chip's.
struct ColorList {
    unsigned address;
    unsigned size;
};
ColorList MakeColorList(int color);

// Clears the picture, and tells whether something was drawn and all of it has the colour.
void ClearPicture();
bool HasColor(int color);
