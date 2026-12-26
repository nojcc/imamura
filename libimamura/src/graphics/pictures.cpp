#include "graphics/pictures.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>

#include <SDL3/SDL.h>

#include "graphics/copies.h"
#include "graphics/device.h"
#include "graphics/finish.h"
#include "imamura/graphics.h"
#include "imamura/memory.h"
#include "imamura/video.h"
#include "video/texture.h"
#include "video/window.h"

namespace Imamura {
namespace Graphics {
namespace {

// Never destroyed, because a program may end while other threads still run.
std::map<unsigned, Picture>& pictures = *new std::map<unsigned, Picture>;
unsigned changeCount = 0;

// Upright, as a screen shows it
struct Finished {
    FinishedForm form;
    unsigned size; // in the memory
    SDL_GPUTexture* texture;
};
std::map<unsigned, Finished>& finishedPictures = *new std::map<unsigned, Finished>;

void ForgetFinished(const MemoryRange& range) {
    std::erase_if(finishedPictures, [&](const auto& entry) {
        if (!Overlap(range, {entry.first, entry.second.size})) {
            return false;
        }
        SDL_ReleaseGPUTexture(GetDevice(), entry.second.texture);
        return true;
    });
}

// The first row of the memory is the screen's left column, from the bottom up.
void StoreFinished(const MemoryRange& range) {
    for (const auto& [address, finished] : finishedPictures) {
        const FinishedForm& form = finished.form;
        if (!Overlap(range, {address, finished.size})) {
            continue;
        }
        const std::vector<unsigned char> pixels = ReadPicture(finished.texture, form.width, form.height);
        const PixelForm pixelForm = GetPixelForm(form.pixelForm);
        auto* next = static_cast<unsigned char*>(GetGraphicsMemory(address, finished.size));
        for (int x = 0; !pixels.empty() && x < form.width; x++) {
            for (int y = form.height - 1; y >= 0; y--) {
                Video::EncodePixel(pixelForm.format, &pixels[(y * form.width + x) * 4], next);
                next += pixelForm.size;
            }
        }
    }
}

MemoryRange GetMemory(unsigned address, const PictureForm& form) {
    return {address, static_cast<unsigned>(form.rowWidth * form.height) * form.bytesPerPixel};
}

unsigned ReadFirstPixel(unsigned address, unsigned size) {
    unsigned value = 0;
    std::memcpy(&value, GetGraphicsMemory(address, size), size);
    return value;
}

// What the memory of a picture was filled with, with red in the lowest byte. The memory has the alpha there.
unsigned ReadFillColor(unsigned address) {
    return SDL_Swap32(ReadFirstPixel(address, 4));
}

// A picture of colours that is at least as large
const Picture* FindColors(unsigned address, int rowWidth, int width, int height) {
    const Picture* picture = FindPicture(address);
    if (!picture || picture->form.isDepth || picture->form.rowWidth != rowWidth || picture->form.width < width ||
        picture->form.height < height) {
        std::fprintf(stderr, "There is no drawn picture of %d by %d at 0x%08X\n", width, height, address);
        return nullptr;
    }
    return picture;
}

void CopyColors(SDL_GPUCommandBuffer* commands, const Picture& from, const Picture& to) {
    SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(commands);
    const SDL_GPUTextureLocation source{from.texture, 0, 0, 0, 0, 0};
    const SDL_GPUTextureLocation target{to.texture, 0, 0, 0, 0, 0};
    SDL_CopyGPUTextureToTexture(pass, &source, &target, static_cast<Uint32>(to.form.width),
                                static_cast<Uint32>(to.form.height), 1, false);
    SDL_EndGPUCopyPass(pass);
}

// A smooth filter gives the average of four pixels when it looks at the corner between them.
void HalveColors(SDL_GPUCommandBuffer* commands, const Picture& from, const Picture& to) {
    const auto width = static_cast<Uint32>(to.form.width);
    const auto height = static_cast<Uint32>(to.form.height);
    SDL_GPUBlitInfo blit{};
    blit.source = {from.texture, 0, 0, 0, 0, 2 * width, 2 * height};
    blit.destination = {to.texture, 0, 0, 0, 0, width, height};
    blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
    blit.filter = SDL_GPU_FILTER_LINEAR;
    SDL_BlitGPUTexture(commands, &blit);
}

} // namespace

Picture* FindPicture(unsigned address) {
    const auto found = pictures.find(address);
    return found == pictures.end() ? nullptr : &found->second;
}

Picture* MakePicture(unsigned address, const PictureForm& form, std::string* error) {
    const MemoryRange memory = GetMemory(address, form);
    if (!GetGraphicsMemory(address, memory.size)) {
        *error = "a picture to draw to is not in the graphics memory";
        return nullptr;
    }
    ForgetFinished(memory);
    std::erase_if(pictures, [&](const auto& entry) {
        if (!Overlap(memory, GetMemory(entry.first, entry.second.form))) {
            return false;
        }
        SDL_ReleaseGPUTexture(GetDevice(), entry.second.texture);
        return true;
    });
    SDL_GPUTexture* texture =
        CreateTexture(form.isDepth ? GetDepthFormat() : kColorFormat,
                      form.isDepth ? SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET
                                   : SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER,
                      form.width, form.height, 1);
    if (!texture) {
        *error = std::string("a picture could not be made: ") + SDL_GetError();
        return nullptr;
    }
    return &(pictures[address] = {form, texture, true, false, 0});
}

void MarkAsDrawn(unsigned address) {
    Picture& picture = pictures.at(address);
    picture.isNewer = true;
    picture.version = ++changeCount;
}

SDL_GPUColorTargetInfo StartColor(unsigned address) {
    Picture& picture = pictures.at(address);
    SDL_GPUColorTargetInfo target{};
    target.texture = picture.texture;
    target.store_op = SDL_GPU_STOREOP_STORE;
    target.load_op = SDL_GPU_LOADOP_LOAD;
    if (picture.needsClearing) {
        target.load_op = SDL_GPU_LOADOP_CLEAR;
        target.clear_color = UnpackColor(ReadFillColor(address));
        picture.needsClearing = false;
    }
    return target;
}

SDL_GPUDepthStencilTargetInfo StartDepth(unsigned address) {
    Picture& picture = pictures.at(address);
    SDL_GPUDepthStencilTargetInfo target{};
    target.texture = picture.texture;
    target.store_op = target.stencil_store_op = SDL_GPU_STOREOP_STORE;
    target.load_op = target.stencil_load_op = SDL_GPU_LOADOP_LOAD;
    if (picture.needsClearing) {
        const unsigned value = ReadFirstPixel(address, picture.form.bytesPerPixel);
        const unsigned highest = picture.form.bytesPerPixel == 2 ? 0xFFFF : 0xFFFFFF;
        target.load_op = target.stencil_load_op = SDL_GPU_LOADOP_CLEAR;
        target.clear_depth = static_cast<float>(value & highest) / static_cast<float>(highest);
        target.clear_stencil = static_cast<Uint8>(picture.form.bytesPerPixel == 4 ? value >> 24 : 0);
        picture.needsClearing = false;
    }
    return target;
}

// Every card has one of the two.
SDL_GPUTextureFormat GetDepthFormat() {
    const bool hasInteger =
        SDL_GPUTextureSupportsFormat(GetDevice(), SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT, SDL_GPU_TEXTURETYPE_2D,
                                     SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
    return hasInteger ? SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT : SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT;
}

MemoryRange GetTextureMemory(const TextureSettings& texture) {
    MemoryRange memory{texture.address, 0};
    for (int level = 0; level < texture.levels; level++) {
        memory.size += static_cast<unsigned>(GetTextureSize(static_cast<TextureFormat>(texture.format),
                                                            texture.width >> level, texture.height >> level));
    }
    return memory;
}

bool FindPictureParts(const TextureSettings& texture, std::vector<PicturePart>* parts) {
    constexpr int kTileSide = 8;
    constexpr int kTileSize = kTileSide * kTileSide * 4;
    const MemoryRange memory = GetTextureMemory(texture);
    for (const auto& [address, picture] : pictures) {
        const PictureForm& form = picture.form;
        if (!picture.isNewer || !Overlap(memory, GetMemory(address, form))) {
            continue;
        }
        // The memory has eight rows of pixels after each other, tile by tile.
        const int rowSize = form.rowWidth * kTileSide * 4;
        const int offset = static_cast<int>(address - texture.address);
        const int row = offset / rowSize - (offset % rowSize < 0 ? 1 : 0);
        const int column = offset - row * rowSize;
        const int x = column / kTileSize * kTileSide;
        if (form.isDepth || texture.format != kRgba8 || texture.levels != 1 || texture.width != form.rowWidth ||
            column % kTileSize != 0 || x + form.width > form.rowWidth) {
            return false;
        }
        parts->push_back({address, x, row * kTileSide});
    }
    return true;
}

void ChangePictureMemory(const MemoryRange& range) {
    ForgetFinished(range);
    for (auto& [address, picture] : pictures) {
        if (Overlap(range, GetMemory(address, picture.form))) {
            picture.isNewer = false;
        }
    }
}

void ClearPictures(const MemoryRange& range) {
    for (auto& [address, picture] : pictures) {
        const MemoryRange memory = GetMemory(address, picture.form);
        if (address >= range.address && memory.size <= range.size && address - range.address <= range.size - memory.size) {
            picture.needsClearing = true;
        }
    }
}

bool FinishPicture(unsigned from, unsigned to, const FinishedForm& form, bool isHalved) {
    const Picture& picture = pictures.at(from);
    const unsigned size =
        static_cast<unsigned>(form.width * form.height) * GetPixelForm(form.pixelForm).size;
    // One that was there and is as large can be drawn over.
    const auto found = finishedPictures.find(to);
    SDL_GPUTexture* texture = nullptr;
    if (found != finishedPictures.end() && found->second.form == form) {
        texture = found->second.texture;
        finishedPictures.erase(found);
    }
    FlushGraphicsMemory(to, size);
    if (!texture) {
        texture = CreateTexture(kColorFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER,
                                form.width, form.height, 1);
    }
    SDL_GPUCommandBuffer* commands = texture ? SDL_AcquireGPUCommandBuffer(GetDevice()) : nullptr;
    const bool isDrawn = commands && DrawUpright(commands, picture.texture, texture, form.height, isHalved);
    if (!commands || !SubmitFinished(commands) || !isDrawn) {
        std::fprintf(stderr, "The picture at 0x%08X could not be finished: %s\n", from, SDL_GetError());
        SDL_ReleaseGPUTexture(GetDevice(), texture);
        return false;
    }
    finishedPictures[to] = {form, size, texture};
    return true;
}

SDL_GPUTexture* FindFinished(unsigned address, const FinishedForm& form) {
    const auto found = finishedPictures.find(address);
    return found != finishedPictures.end() && found->second.form == form ? found->second.texture : nullptr;
}

void StorePictures(const MemoryRange& range) {
    StoreFinished(range);
    constexpr int kTileSide = 8;
    for (const auto& [address, picture] : pictures) {
        const PictureForm& form = picture.form;
        const MemoryRange memory = GetMemory(address, form);
        if (!picture.isNewer || !Overlap(range, memory)) {
            continue;
        }
        const std::vector<unsigned char> pixels =
            form.isDepth ? std::vector<unsigned char>() : ReadPicture(picture.texture, form.width, form.height);
        if (pixels.empty()) {
            std::fprintf(stderr, "What was drawn at 0x%08X could not be written to the memory\n", address);
            continue;
        }
        auto* bytes = static_cast<unsigned char*>(GetGraphicsMemory(address, memory.size));
        for (int y = 0; y < form.height; y++) {
            for (int x = 0; x < form.width; x++) {
                const int tile = y / kTileSide * kTileSide * form.rowWidth + x / kTileSide * kTileSide * kTileSide;
                const unsigned pixel = Video::FindTilePixel(static_cast<unsigned>(x % kTileSide),
                                                            static_cast<unsigned>(y % kTileSide));
                Video::EncodePixel(kRgba8, &pixels[(y * form.width + x) * 4],
                                   bytes + (static_cast<std::size_t>(tile) + pixel) * 4);
            }
        }
    }
}

void ForgetPictures() {
    for (const auto& [address, picture] : pictures) {
        SDL_ReleaseGPUTexture(GetDevice(), picture.texture);
    }
    pictures.clear();
    ForgetFinished({0, ~0u});
    ForgetFinishing();
}

} // namespace Graphics

using namespace Graphics;

bool CopyPicture(unsigned from, int fromRow, unsigned to, int toRow, int width, int height, bool isHalved) {
    const Picture* source = FindColors(from, fromRow, width, height);
    if (!source) {
        return false;
    }
    const int scale = isHalved ? 2 : 1;
    const PictureForm form{width / scale, height / scale, toRow, false, source->form.bytesPerPixel};
    std::string error;
    if (width <= 0 || height <= 0 || width % scale != 0 || height % scale != 0 || form.width > toRow) {
        error = "it does not fit there";
    } else if (Overlap(GetMemory(from, source->form), GetMemory(to, form))) {
        error = "it is there itself";
    }
    Picture* target = FindPicture(to);
    if (error.empty() && (!target || target->form != form)) {
        target = MakePicture(to, form, &error);
    }
    SDL_GPUCommandBuffer* commands = error.empty() ? SDL_AcquireGPUCommandBuffer(GetDevice()) : nullptr;
    if (commands) {
        if (source->needsClearing) { // nothing was drawn since it was filled
            const SDL_GPUColorTargetInfo color = StartColor(from);
            SDL_EndGPURenderPass(SDL_BeginGPURenderPass(commands, &color, 1, nullptr));
        }
        if (isHalved) {
            HalveColors(commands, *source, *target);
        } else {
            CopyColors(commands, *source, *target);
        }
        target->needsClearing = false;
        MarkAsDrawn(to);
    }
    if (!commands || !SDL_SubmitGPUCommandBuffer(commands)) {
        std::fprintf(stderr, "The picture at 0x%08X could not be copied to 0x%08X: %s\n", from, to,
                     error.empty() ? SDL_GetError() : error.c_str());
        return false;
    }
    return true;
}

bool ShowDrawnPicture(unsigned address, int width, int height, bool isHalved, bool isTouch) {
    const int screenWidth = isTouch ? kTouchWidth : kTopWidth;
    const int screenHeight = isTouch ? kTouchHeight : kTopHeight;
    if (height != screenWidth || width != screenHeight * (isHalved ? 2 : 1)) {
        std::fprintf(stderr, "A picture of %d by %d does not fit on the screen\n", width, height);
        return false;
    }
    const Picture* picture = FindColors(address, width, width, height);
    if (!picture) {
        return false;
    }
    const bool isShown = !picture->needsClearing &&
                         Video::DrawOnScreen(isTouch, [&](SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target) {
        return DrawUpright(commands, picture->texture, target, screenHeight, isHalved);
    });
    if (isShown) {
        return true;
    }
    std::vector<unsigned char> pixels(static_cast<std::size_t>(screenWidth * screenHeight * 4));
    if (!TransferPicture(address, width, height, isHalved, pixels.data())) {
        return false;
    }
    ShowImages(isTouch ? nullptr : pixels.data(), isTouch ? pixels.data() : nullptr);
    return true;
}

bool TransferPicture(unsigned address, int width, int height, bool isHalved, unsigned char* pixels) {
    const Picture* picture = FindColors(address, width, width, height);
    if (!picture) {
        return false;
    }
    std::vector<unsigned char> drawn;
    if (picture->needsClearing) { // nothing was drawn since it was filled
        const unsigned color = ReadFillColor(address);
        for (int i = 0; i < width * height * 4; i++) {
            drawn.push_back(static_cast<unsigned char>(color >> (8 * (i % 4))));
        }
    } else {
        drawn = ReadPicture(picture->texture, width, height);
    }
    if (drawn.empty()) {
        return false;
    }
    // The first row of the picture is the screen's left column, from the bottom up.
    const int merged = isHalved ? 2 : 1;
    const int rows = width / merged;
    for (int y = 0; y < rows; y++) {
        for (int x = 0; x < height; x++) {
            const unsigned char* source = &drawn[(x * width + (rows - 1 - y) * merged) * 4];
            unsigned char* target = &pixels[(y * height + x) * 4];
            for (int i = 0; i < 4; i++) {
                target[i] = static_cast<unsigned char>((source[i] + source[i + (merged - 1) * 4]) / 2);
            }
        }
    }
    return true;
}

} // namespace Imamura
