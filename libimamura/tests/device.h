// For the tests that draw. A machine without a graphics card the library can use skips them, unless
// IMAMURA_TEST_NEEDS_GRAPHICS is set: then they fail, so that a machine that has one can't stop drawing unnoticed.
#pragma once

#include <SDL3/SDL_hints.h>

#include "imamura/graphics.h"
#include "test.h"

inline void OpenDevice() {
    SDL_SetHint(SDL_HINT_MAC_BACKGROUND_APP, "1"); // no icon in the Dock
    if (!Imamura::OpenGraphics()) {
        CHECK(!std::getenv("IMAMURA_TEST_NEEDS_GRAPHICS"));
        Skip("no graphics card that the library can use");
    }
}
