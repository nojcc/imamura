// The graphics card, through SDL's GPU API.
#pragma once

#include <vector>

#include <SDL3/SDL_gpu.h>

namespace Imamura::Graphics {

// Null until OpenGraphics has succeeded.
SDL_GPUDevice* GetDevice();

// Waits for everything sent to the graphics card, then copies a picture of 4 bytes a pixel, from the top left along the
// rows. Empty, with the reason on the error output, when that fails.
std::vector<unsigned char> ReadPicture(SDL_GPUTexture* picture, int width, int height);

} // namespace Imamura::Graphics
