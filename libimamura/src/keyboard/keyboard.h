// The open panel, and how the keyboard, the mouse and controllers reach it
#pragma once

#include <functional>
#include <string>

#include <SDL3/SDL_events.h>

#include "keyboard/panel.h"

namespace Imamura::Keyboard {

// Opens the panel over the touch screen. Any thread may call it, and one panel can be open at a time: false when there
// is one. When the player is done, `onEnd` gets the text on the thread that updates the window, with the panel gone.
bool Open(Question question, std::function<void(bool isAccepted, const std::u16string& text)> onEnd);

// While it is open, the program gets no input. Any thread may call it.
bool IsOpen();

// What controllers and touches do. The buttons are those of the 3DS.
struct Controls {
    unsigned int buttons;
    bool isTouched;
    int x;
    int y;
};

// These belong to the thread that updates the window. They want every event and be called every time, panel or not, to
// know what was already held when it opens.
void HandleEvent(const SDL_Event& event);
void Update(const Controls& controls, SDL_Window* window);

// The panel's picture at this size, or null when none is open. `isNew` says whether it has changed since the last call.
const Image* GetImage(int width, int height, bool* isNew);

// Whether the window has to be drawn again because of the panel
bool NeedsDrawing();

} // namespace Imamura::Keyboard
