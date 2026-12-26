// Pictures in the graphics memory that are ready for a screen
#pragma once

namespace Imamura::Graphics {

struct ScreenPicture {
    unsigned address;
    unsigned rowSize; // in bytes. A row is a column of the screen, from the bottom up
    unsigned form;    // by the numbers of GetPixelForm
};

// Shows a picture on the top or the touch screen. One that was drawn stays on the graphics card where the card draws the
// window. False, with the reason on the error output, when there is no such picture. The screen keeps what it has then.
bool ShowPicture(const ScreenPicture& picture, bool isTouch);

} // namespace Imamura::Graphics
