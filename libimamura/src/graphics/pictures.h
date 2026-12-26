// The pictures the chip draws to, by their address. They are on the graphics card alone: the memory at that address
// keeps what it had before.
#pragma once

#include <string>
#include <vector>

#include <SDL3/SDL_gpu.h>

#include "graphics/memory.h"
#include "graphics/settings.h"

namespace Imamura::Graphics {

// Pictures at the same address that differ in this are not the same one.
struct PictureForm {
    int width;
    int height;
    int rowWidth; // how many pixels a row has in memory. A picture can be a part of a wider one
    bool isDepth;
    unsigned bytesPerPixel;

    bool operator==(const PictureForm&) const = default;
};

struct Picture {
    PictureForm form;
    SDL_GPUTexture* texture;
    bool needsClearing; // nothing was drawn since its memory was filled
    bool isNewer;       // than what its memory has
    unsigned version;   // another number after every change
};

// A picture in the memory of a texture
struct PicturePart {
    unsigned address;
    int x; // where it starts in the texture. The first row of both is the first one in memory
    int y; // below 0 when the texture starts inside the picture
};

// Null when nothing was drawn or copied to the address.
Picture* FindPicture(unsigned address);

// Makes a picture, which takes the place of all others in its memory. Null, with the reason, when that is not possible.
Picture* MakePicture(unsigned address, const PictureForm& form, std::string* error);

// To call for every draw, in their order.
void MarkAsDrawn(unsigned address);

// What a pass needs to draw to a picture. The pass clears it when that is needed.
SDL_GPUColorTargetInfo StartColor(unsigned address);
SDL_GPUDepthStencilTargetInfo StartDepth(unsigned address);
SDL_GPUTextureFormat GetDepthFormat();

// With all levels
MemoryRange GetTextureMemory(const TextureSettings& texture);

// Adds the pictures in a texture's memory that are newer than it. False when the texture can't show one of them.
bool FindPictureParts(const TextureSettings& texture, std::vector<PicturePart>* parts);

// Says that memory has changed, so that textures have what is in it and not what was drawn there before.
void ChangePictureMemory(const MemoryRange& range);

// Says that memory was filled. The pictures in it start with that when they are drawn to again.
void ClearPictures(const MemoryRange& range);

// Turns a drawn picture upright for a screen and keeps it on the card, as what an address has from now on. It takes the
// place of all others in that memory. False when it can't be.
struct FinishedForm {
    int width; // of the screen
    int height;
    unsigned pixelForm; // what the memory would have, by the number that screens have for it

    bool operator==(const FinishedForm&) const = default;
};
bool FinishPicture(unsigned from, unsigned to, const FinishedForm& form, bool isHalved);

// Null when the memory at the address has something else.
SDL_GPUTexture* FindFinished(unsigned address, const FinishedForm& form);

// Writes what was drawn there to the memory, where that is not so yet. Depths are left out.
void StorePictures(const MemoryRange& range);

void ForgetPictures();

} // namespace Imamura::Graphics
