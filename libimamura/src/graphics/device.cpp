#include "graphics/device.h"

#include <cstdio>
#include <cstring>

#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include "graphics/draw.h"
#include "imamura/graphics.h"
#include "imamura/video.h"
#include "video/window.h"

namespace Imamura {
namespace Graphics {
namespace {

#ifdef NDEBUG
constexpr bool kChecksCalls = false;
#else
constexpr bool kChecksCalls = true;
#endif

SDL_GPUDevice* device = nullptr;

} // namespace

SDL_GPUDevice* GetDevice() {
    return device;
}

SDL_GPUTexture* CreateTexture(SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags usage, int width, int height,
                              int levels) {
    SDL_GPUTextureCreateInfo description{};
    description.format = format;
    description.usage = usage;
    description.width = static_cast<Uint32>(width);
    description.height = static_cast<Uint32>(height);
    description.layer_count_or_depth = 1;
    description.num_levels = static_cast<Uint32>(levels);
    return SDL_CreateGPUTexture(device, &description);
}

SDL_FColor UnpackColor(unsigned color) {
    const auto part = [&](int shift) { return static_cast<float>(color >> shift & 0xFF) / 255; };
    return {part(0), part(8), part(16), part(24)};
}

std::vector<unsigned char> ReadPicture(SDL_GPUTexture* picture, int width, int height) {
    std::vector<unsigned char> pixels;
    SDL_GPUTransferBufferCreateInfo description{};
    description.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    description.size = static_cast<Uint32>(width * height * 4);
    SDL_GPUTransferBuffer* buffer = SDL_CreateGPUTransferBuffer(device, &description);
    SDL_GPUCommandBuffer* commands = buffer ? SDL_AcquireGPUCommandBuffer(device) : nullptr;
    if (commands) {
        SDL_GPUTextureRegion source{};
        source.texture = picture;
        source.w = static_cast<Uint32>(width);
        source.h = static_cast<Uint32>(height);
        source.d = 1;
        SDL_GPUTextureTransferInfo target{};
        target.transfer_buffer = buffer;
        SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(commands);
        SDL_DownloadFromGPUTexture(pass, &source, &target);
        SDL_EndGPUCopyPass(pass);
        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
        const void* data = fence && SDL_WaitForGPUFences(device, true, &fence, 1)
                               ? SDL_MapGPUTransferBuffer(device, buffer, false)
                               : nullptr;
        if (data) {
            pixels.resize(description.size);
            std::memcpy(pixels.data(), data, pixels.size());
            SDL_UnmapGPUTransferBuffer(device, buffer);
        }
        SDL_ReleaseGPUFence(device, fence);
    }
    if (pixels.empty()) {
        std::fprintf(stderr, "A drawn picture could not be read: %s\n", SDL_GetError());
    }
    SDL_ReleaseGPUTransferBuffer(device, buffer);
    return pixels;
}

} // namespace Graphics

using namespace Graphics;

bool OpenGraphics() {
    if (device) {
        return true;
    }
    SDL_SetMainReady();
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "The graphics card could not be used: %s\n", SDL_GetError());
        return false;
    }
    // Vertex programs are translated to Metal's language, so only a card that takes it will do.
    const bool checksCalls = SDL_GetHintBoolean(kCheckHint, kChecksCalls);
    device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL, checksCalls, nullptr);
    if (!device) {
        std::fprintf(stderr, "There is no graphics card that can be used: %s\n", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
    return device;
}

void CloseGraphics() {
    if (device) {
        if (Video::UsesCard()) {
            CloseWindow();
        }
        ForgetDrawings();
        SDL_DestroyGPUDevice(device);
        device = nullptr;
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
}

} // namespace Imamura
