#include <cstddef>
#include <cstdio>
#include <mutex>
#include <vector>

#include "graphics/copies.h"
#include "graphics/pictures.h"
#include "graphics/service.h"
#include "imamura/memory.h"
#include "imamura/video.h"
#include "video/texture.h"
#include "video/window.h"

namespace Imamura::Graphics {
void ShowPicture(int screen, const ScreenPicture& picture) {
    const int width = screen == 0 ? kTopWidth : kTouchWidth;
    const int height = screen == 0 ? kTopHeight : kTouchHeight;
    const unsigned number = picture.format & 7;
    const PixelForm form = GetPixelForm(number);
    // The rows of the picture are the columns of the screen, from the bottom up.
    const unsigned long long size =
        static_cast<unsigned long long>(picture.rowSize) * (width - 1) + form.size * height;
    const auto* memory = static_cast<const unsigned char*>(
        form.size && size <= kMainMemorySize
            ? GetProgramMemory(picture.leftAddress, static_cast<unsigned>(size)) : nullptr);
    if (!memory) {
        std::fprintf(stderr, "A screen has no picture at 0x%08X with rows of %u bytes in format %u\n",
                     picture.leftAddress, picture.rowSize, number);
        return;
    }
    std::unique_lock lock(GetChipMutex());
    const unsigned address = GetChipAddress(picture.leftAddress);
    SDL_GPUTexture* finished =
        picture.rowSize == form.size * height ? FindFinished(address, {width, height, number}) : nullptr;
    const bool isShown =
        finished && Video::DrawOnScreen(screen == 1, [&](SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target) {
            const SDL_GPUTextureLocation from{finished, 0, 0, 0, 0, 0};
            const SDL_GPUTextureLocation to{target, 0, 0, 0, 0, 0};
            SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(commands);
            SDL_CopyGPUTextureToTexture(pass, &from, &to, static_cast<Uint32>(width), static_cast<Uint32>(height), 1,
                                        false);
            SDL_EndGPUCopyPass(pass);
            return true;
        });
    if (isShown) {
        return;
    }
    StorePictures({address, static_cast<unsigned>(size)});
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width * height * 4));
    for (int x = 0; x < width; x++) {
        const unsigned char* pixel = memory + static_cast<std::size_t>(picture.rowSize) * x;
        for (int y = height - 1; y >= 0; y--) {
            Video::DecodePixel(form.format, pixel, &pixels[(y * width + x) * 4]);
            pixel += form.size;
        }
    }
    lock.unlock();
    ShowImages(screen == 0 ? pixels.data() : nullptr, screen == 0 ? nullptr : pixels.data());
}

} // namespace Imamura::Graphics
