// Finished pictures: drawn pictures turned upright for a screen, still on the graphics card
#pragma once

#include <SDL3/SDL_gpu.h>

namespace Imamura::Graphics {

// Draws a picture into a texture the way it goes to a screen: turned, so that its first row becomes the left column
// from the bottom up. With isHalved, each two pixels that end up above each other become one. The texture is as wide as
// the picture is high. False, with the reason in SDL_GetError, when that fails.
bool DrawUpright(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* picture, SDL_GPUTexture* target, int targetHeight,
                 bool isHalved);

// Submits commands that finish a picture. Waits first when the card is some pictures behind, so that a program that
// draws faster than the card does not get ever further ahead of what is seen.
bool SubmitFinished(SDL_GPUCommandBuffer* commands);

void ForgetFinishing();

} // namespace Imamura::Graphics
