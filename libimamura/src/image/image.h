#pragma once

#include <SDL3/SDL_iostream.h>

#include "imamura/image.h"

namespace Imamura {

// As the one that takes a path. Closes the stream when the image is closed or cannot be opened.
Image* OpenImage(SDL_IOStream* stream, const char** error);

} // namespace Imamura
