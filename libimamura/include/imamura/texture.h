// Turns the pixels of a texture from the form the 3DS's graphics chip takes into plain ones.
#ifndef IMAMURA_TEXTURE_H
#define IMAMURA_TEXTURE_H

namespace Imamura {

// With the numbers the chip has for them.
enum TextureFormat {
    kRgba8,
    kRgb8,
    kRgba5551,
    kRgb565,
    kRgba4,
    kLa8,
    kHilo8,
    kL8,
    kA8,
    kLa4,
    kL4,
    kA4,
    kEtc1,
    kEtc1A4
};
const int kTextureFormatCount = 14;

const char* GetTextureFormatName(TextureFormat format);

// How many bytes a texture without its smaller levels takes. 0 when the chip has no such format or size: both sides
// have to be multiples of 8 below 2048.
unsigned long long GetTextureSize(TextureFormat format, int width, int height);

// Writes 4 bytes a pixel: red, green, blue and alpha, from the top left along the rows. They are what a shader of the
// chip gets, so a format without colours is black and one without alpha is opaque. False, with nothing written, when
// the size is not one the chip has or there is too little data.
bool DecodeTexture(TextureFormat format, int width, int height, const void* data, unsigned long long size,
                   unsigned char* pixels);

} // namespace Imamura

#endif
