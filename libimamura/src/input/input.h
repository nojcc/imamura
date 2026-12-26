// How the window hands over what the user does. Both run on the main thread.
#pragma once

#include <SDL3/SDL_events.h>

#include "keyboard/keyboard.h"

namespace Imamura::Input {

void HandleEvent(const SDL_Event& event);

// Follows what changes with time alone, after the events have been handled.
void Update();

// What reaches the panel for entering text: controllers and touches, and no keys
Keyboard::Controls GetPanelControls();

} // namespace Imamura::Input
