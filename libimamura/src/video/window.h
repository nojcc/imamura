// What the library's other parts and its tests need from the window.
#pragma once

#include <functional>

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_surface.h>
#include <SDL3/SDL_video.h>

namespace Imamura::Video {

struct Area {
    int x;
    int y;
    int width;
    int height;
};

// Where the screens go in a window, in the window's pixels.
struct Layout {
    int scale;
    Area top;
    Area touch;
};

// The largest whole scale at which both screens fit, or 1, with the screens in the middle.
Layout FitScreens(int width, int height);

// Finds the touch screen's pixel under a point of the window, given in the units of SDL's mouse events. A point beside
// the touch screen gives the nearest pixel. Returns whether the point is on the screen.
bool FindTouchPixel(float windowX, float windowY, int* x, int* y);

// What the window shows, as SDL_PIXELFORMAT_RGBA32. The caller destroys it.
SDL_Surface* ReadWindow();

// Whether the graphics card draws the window. It does when OpenGraphics came before OpenWindow and the card can.
bool UsesCard();

// Changes what a screen shows on the graphics card. The function draws the whole texture, which is as large as the
// screen. False when the card does not draw the window or the function returns false. Any thread may call this.
bool DrawOnScreen(bool isTouch, const std::function<bool(SDL_GPUCommandBuffer*, SDL_GPUTexture*)>& draw);

// Keeps windows that are opened from now on hidden, for tests.
void HideWindow();

// Shows where a controller's pointer is on the touch screen, or hides it.
void ShowPointer(bool isVisible, int x, int y);

// The open window, or null.
SDL_Window* GetWindow();

} // namespace Imamura::Video
