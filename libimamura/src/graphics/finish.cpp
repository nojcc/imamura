#include "graphics/finish.h"

#include <cstring>
#include <iterator>

#include "graphics/device.h"

namespace Imamura::Graphics {
namespace {

// One triangle covers the target. Pixels are read by their number and not through a filter, and the mean of two is
// rounded down, which was chosen, so that this gives the same bytes as TransferPicture.
constexpr const char* kProgram = R"(
#include <metal_stdlib>
using namespace metal;

vertex float4 cover(uint index [[vertex_id]]) {
    return float4(index == 1 ? 3 : -1, index == 2 ? 3 : -1, 0, 1);
}

struct Numbers {
    uint rows;
    uint merged;
};

fragment float4 turn(float4 position [[position]], texture2d<float> picture [[texture(0)]],
                     sampler unused [[sampler(0)]], constant Numbers& numbers [[buffer(0)]]) {
    const uint2 at = uint2(position.xy);
    const uint2 place = uint2((numbers.rows - 1 - at.y) * numbers.merged, at.x);
    const uint4 first = uint4(round(picture.read(place) * 255));
    const uint4 second = uint4(round(picture.read(place + uint2(numbers.merged - 1, 0)) * 255));
    return float4((first + second) / 2) / 255;
}
)";

struct Numbers {
    Uint32 rows;
    Uint32 merged;
};

SDL_GPUGraphicsPipeline* pipeline = nullptr;
SDL_GPUSampler* sampler = nullptr;

// Of the last pictures, the oldest at the place the next one takes
SDL_GPUFence* fences[4] = {};
int nextFence = 0;

SDL_GPUShader* CreateShader(const char* function, SDL_GPUShaderStage stage) {
    const bool isFragment = stage == SDL_GPU_SHADERSTAGE_FRAGMENT;
    SDL_GPUShaderCreateInfo description{};
    description.code = reinterpret_cast<const Uint8*>(kProgram);
    description.code_size = std::strlen(kProgram);
    description.entrypoint = function;
    description.format = SDL_GPU_SHADERFORMAT_MSL;
    description.stage = stage;
    description.num_samplers = isFragment ? 1 : 0;
    description.num_uniform_buffers = isFragment ? 1 : 0;
    return SDL_CreateGPUShader(GetDevice(), &description);
}

bool Prepare() {
    if (!pipeline) {
        SDL_GPUShader* vertices = CreateShader("cover", SDL_GPU_SHADERSTAGE_VERTEX);
        SDL_GPUShader* pixels = CreateShader("turn", SDL_GPU_SHADERSTAGE_FRAGMENT);
        if (vertices && pixels) {
            SDL_GPUColorTargetDescription target{};
            target.format = kColorFormat;
            SDL_GPUGraphicsPipelineCreateInfo description{};
            description.vertex_shader = vertices;
            description.fragment_shader = pixels;
            description.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            description.target_info.color_target_descriptions = &target;
            description.target_info.num_color_targets = 1;
            pipeline = SDL_CreateGPUGraphicsPipeline(GetDevice(), &description);
        }
        SDL_ReleaseGPUShader(GetDevice(), vertices);
        SDL_ReleaseGPUShader(GetDevice(), pixels);
    }
    if (!sampler) {
        const SDL_GPUSamplerCreateInfo description{};
        sampler = SDL_CreateGPUSampler(GetDevice(), &description);
    }
    return pipeline && sampler;
}

} // namespace

bool DrawUpright(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* picture, SDL_GPUTexture* target, int targetHeight,
                 bool isHalved) {
    if (!Prepare()) {
        return false;
    }
    SDL_GPUColorTargetInfo color{};
    color.texture = target;
    color.load_op = SDL_GPU_LOADOP_DONT_CARE;
    color.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &color, 1, nullptr);
    if (!pass) {
        return false;
    }
    const Numbers numbers{static_cast<Uint32>(targetHeight), isHalved ? 2u : 1u};
    const SDL_GPUTextureSamplerBinding binding{picture, sampler};
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
    SDL_PushGPUFragmentUniformData(commands, 0, &numbers, sizeof(numbers));
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
    return true;
}

bool SubmitFinished(SDL_GPUCommandBuffer* commands) {
    SDL_GPUFence*& fence = fences[nextFence];
    nextFence = (nextFence + 1) % static_cast<int>(std::size(fences));
    if (fence) {
        SDL_WaitForGPUFences(GetDevice(), true, &fence, 1);
        SDL_ReleaseGPUFence(GetDevice(), fence);
    }
    fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
    return fence != nullptr;
}

void ForgetFinishing() {
    for (SDL_GPUFence*& fence : fences) {
        if (fence) {
            SDL_ReleaseGPUFence(GetDevice(), fence);
        }
        fence = nullptr;
    }
    if (pipeline) {
        SDL_ReleaseGPUGraphicsPipeline(GetDevice(), pipeline);
    }
    if (sampler) {
        SDL_ReleaseGPUSampler(GetDevice(), sampler);
    }
    pipeline = nullptr;
    sampler = nullptr;
}

} // namespace Imamura::Graphics
