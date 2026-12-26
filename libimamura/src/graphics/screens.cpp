#include "graphics/screens.h"

#include <cstddef>
#include <cstdio>
#include <vector>

#include "graphics/copies.h"
#include "graphics/pictures.h"
#include "imamura/memory.h"
#include "imamura/video.h"
#include "video/texture.h"
#include "video/window.h"

namespace Imamura::Graphics {

bool ShowPicture(const ScreenPicture& picture, bool isTouch) {
    const int width = isTouch ? kTouchWidth : kTopWidth;
    const int height = isTouch ? kTouchHeight : kTopHeight;
    const PixelForm form = GetPixelForm(picture.form);
    const unsigned long long size =
        static_cast<unsigned long long>(picture.rowSize) * (width - 1) + form.size * height;
    const auto* memory = static_cast<const unsigned char*>(
        form.size && size <= kMainMemorySize
            ? GetGraphicsMemory(picture.address, static_cast<unsigned>(size)) : nullptr);
    if (!memory) {
        std::fprintf(stderr, "A screen has no picture at 0x%08X with rows of %u bytes in form %u\n", picture.address,
                     picture.rowSize, picture.form);
        return false;
    }
    SDL_GPUTexture* finished = picture.rowSize == form.size * height
                                   ? FindFinished(picture.address, {width, height, picture.form}) : nullptr;
    const bool isShown =
        finished && Video::DrawOnScreen(isTouch, [&](SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target) {
            const SDL_GPUTextureLocation from{finished, 0, 0, 0, 0, 0};
            const SDL_GPUTextureLocation to{target, 0, 0, 0, 0, 0};
            SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(commands);
            SDL_CopyGPUTextureToTexture(pass, &from, &to, static_cast<Uint32>(width), static_cast<Uint32>(height), 1,
                                        false);
            SDL_EndGPUCopyPass(pass);
            return true;
        });
    if (isShown) {
        return true;
    }
    StorePictures({picture.address, static_cast<unsigned>(size)});
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width * height * 4));
    for (int x = 0; x < width; x++) {
        const unsigned char* pixel = memory + static_cast<std::size_t>(picture.rowSize) * x;
        for (int y = height - 1; y >= 0; y--) {
            Video::DecodePixel(form.format, pixel, &pixels[(y * width + x) * 4]);
            pixel += form.size;
        }
    }
    ShowImages(isTouch ? nullptr : pixels.data(), isTouch ? pixels.data() : nullptr);
    return true;
}

} // namespace Imamura::Graphics
