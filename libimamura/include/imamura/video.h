// The 3DS's two screens, in one window: the top screen above the touch screen, both at the same whole-number scale.
#ifndef IMAMURA_VIDEO_H
#define IMAMURA_VIDEO_H

namespace Imamura {

const int kTopWidth = 400;
const int kTopHeight = 240;
const int kTouchWidth = 320;
const int kTouchHeight = 240;

// These four belong to the thread main runs on, because some systems let no other thread use windows.

// Opens the window. False, with the reason on the error output, when that fails. After OpenGraphics, the graphics card
// draws it, and pictures it has drawn go there without a way through the memory.
bool OpenWindow(const char* title);
void CloseWindow();

// Handles what has happened since the last call and draws the screens if they have changed. Meant to be called all the
// time, by the loop RunProgram runs for the host. False once the user has asked to close the window. Input needs it
// too, and gets by without a window.
bool UpdateWindow();

// Saves what the window shows as a PNG file.
bool SaveWindowImage(const char* path);

// Any thread may call these.

// Sets the images of the screens: 4 bytes a pixel, red, green, blue and one that is not used, from the top left along
// the rows. They are copied and appear together. A null image leaves that screen as it is.
void ShowImages(const unsigned char* top, const unsigned char* touch);

// Shows both screens black, whatever their images are, until it is called with false.
void SetScreensBlack(bool isBlack);

} // namespace Imamura

#endif
