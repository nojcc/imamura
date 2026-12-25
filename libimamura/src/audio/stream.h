// The stream behind the sound output, which the library's tests read directly.
#pragma once

#include <SDL3/SDL_audio.h>

namespace Imamura::Audio {

// Makes blocks as they are asked for. The caller destroys it.
SDL_AudioStream* CreateStream();

// Whether a device takes the blocks.
bool IsOpen();

} // namespace Imamura::Audio
