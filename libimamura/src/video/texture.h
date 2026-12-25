#pragma once

#include "imamura/texture.h"

namespace Imamura::Video {

// Turns one pixel of any format but the compressed ones into red, green, blue and alpha.
void DecodePixel(TextureFormat format, const unsigned char* data, unsigned char* pixel);

} // namespace Imamura::Video
