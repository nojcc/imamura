#pragma once

#include "imamura/texture.h"

namespace Imamura::Video {

// Turns one pixel of any format but the compressed ones into red, green, blue and alpha.
void DecodePixel(TextureFormat format, const unsigned char* data, unsigned char* pixel);

// The other way, for the five formats with red, green and blue. Bits there is no room for are dropped.
void EncodePixel(TextureFormat format, const unsigned char* pixel, unsigned char* data);

// Which pixel of a tile in memory is the one in a column and a row
unsigned FindTilePixel(unsigned column, unsigned row);

} // namespace Imamura::Video
