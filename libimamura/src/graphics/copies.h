// The chip's copies from one place in the graphics memory to another. A drawn picture stays on the graphics card where
// that is possible, and is written to the memory first where it is not. The addresses are the chip's. Each returns
// false, with the reason on the error output, when it can't be done.
#pragma once

#include "imamura/texture.h"

namespace Imamura::Graphics {

struct PixelForm {
    TextureFormat format;
    unsigned size; // in bytes, 0 when there is no such form
};

// By the numbers that screens and transfers have for them, which are not those of textures
PixelForm GetPixelForm(unsigned number);

bool CopyMemory(unsigned from, unsigned to, unsigned size);

// The start of every row of a picture, to the same place in the rows of another one that is as wide. What follows in
// each row stays as it was. The game asks for nothing else of this kind, so all numbers have to be steps of 16 and none
// can be 0. See docs/graphics.md.
struct RowCopy {
    unsigned from;
    unsigned to;
    unsigned width; // the bytes that are copied of each row
    unsigned gap;   // and those that follow them
    unsigned size;  // all that are copied
};
bool CopyRows(const RowCopy& copy);

enum Scaling { kNotScaled, kHalfWidth, kHalfSize };

// A picture in tiles, or in rows
struct Transfer {
    unsigned from;
    unsigned to;
    unsigned fromWidth;
    unsigned fromHeight;
    unsigned toWidth; // before the scaling. Less than there is leaves out the right and the bottom
    unsigned toHeight;
    unsigned fromForm;
    unsigned toForm;
    bool isFromTiled;
    bool isToTiled;
    bool isFlipped; // the first row becomes the last
    unsigned scaling;
};
bool TransferMemory(const Transfer& transfer);

} // namespace Imamura::Graphics
