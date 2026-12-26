// The graphics card, through SDL's GPU API.
#pragma once

#include <vector>

#include <SDL3/SDL_gpu.h>

namespace Imamura::Graphics {

constexpr SDL_GPUTextureFormat kColorFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

// An SDL hint. With "1", SDL checks every call, as it does without optimisation.
constexpr const char* kCheckHint = "IMAMURA_CHECK_GRAPHICS";

// Null until OpenGraphics has succeeded.
SDL_GPUDevice* GetDevice();

SDL_GPUTexture* CreateTexture(SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags usage, int width, int height,
                              int levels);

// From a byte for each part, with red in the lowest one
SDL_FColor UnpackColor(unsigned color);

// Waits for everything sent to the graphics card, then copies a picture of 4 bytes a pixel, from the top left along the
// rows. Empty, with the reason on the error output, when that fails.
std::vector<unsigned char> ReadPicture(SDL_GPUTexture* picture, int width, int height);

} // namespace Imamura::Graphics
