// Draws without a window and compares the picture.
#include "device.h"

#include "graphics/device.h"

using namespace Imamura;

const int kSize = 16;

// Clears a picture to a colour, and draws a triangle over its lower left half if there is a pipeline.
static std::vector<unsigned char> Draw(SDL_GPUGraphicsPipeline* pipeline) {
    SDL_GPUDevice* device = Graphics::GetDevice();
    SDL_GPUTextureCreateInfo description{};
    description.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    description.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    description.width = description.height = kSize;
    description.layer_count_or_depth = description.num_levels = 1;
    SDL_GPUTexture* picture = SDL_CreateGPUTexture(device, &description);
    CHECK(picture);
    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device);
    CHECK(commands);
    SDL_GPUColorTargetInfo target{};
    target.texture = picture;
    target.clear_color = {1, 0.2f, 0, 1};
    target.load_op = SDL_GPU_LOADOP_CLEAR;
    target.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &target, 1, nullptr);
    if (pipeline) {
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    }
    SDL_EndGPURenderPass(pass);
    CHECK(SDL_SubmitGPUCommandBuffer(commands));
    const std::vector<unsigned char> pixels = Graphics::ReadPicture(picture, kSize, kSize);
    CHECK(pixels.size() == kSize * kSize * 4);
    SDL_ReleaseGPUTexture(device, picture);
    return pixels;
}

static void CheckPixel(const std::vector<unsigned char>& pixels, int x, int y, const unsigned char (&expected)[4]) {
    CHECK(std::memcmp(&pixels[(y * kSize + x) * 4], expected, 4) == 0);
}

const unsigned char kBackground[4] = {255, 51, 0, 255};

static void Clear() {
    OpenDevice();
    const std::vector<unsigned char> pixels = Draw(nullptr);
    for (int i = 0; i < kSize * kSize; i++) {
        CheckPixel(pixels, i % kSize, i / kSize, kBackground);
    }
    CloseGraphics();
}

static void Triangle() {
    OpenDevice();
    const char* code = R"(
#include <metal_stdlib>
using namespace metal;
vertex float4 corner(uint i [[vertex_id]]) {
    const float2 corners[3] = {{-1, 1}, {-1, -1}, {1, -1}};
    return float4(corners[i], 0, 1);
}
fragment float4 color() {
    return float4(0, 0.4, 1, 1);
}
)";
    SDL_GPUShaderCreateInfo shader{};
    shader.code = reinterpret_cast<const Uint8*>(code);
    shader.code_size = std::strlen(code);
    shader.format = SDL_GPU_SHADERFORMAT_MSL;
    shader.entrypoint = "corner";
    shader.stage = SDL_GPU_SHADERSTAGE_VERTEX;
    SDL_GPUGraphicsPipelineCreateInfo description{};
    description.vertex_shader = SDL_CreateGPUShader(Graphics::GetDevice(), &shader);
    shader.entrypoint = "color";
    shader.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
    description.fragment_shader = SDL_CreateGPUShader(Graphics::GetDevice(), &shader);
    CHECK(description.vertex_shader && description.fragment_shader);
    SDL_GPUColorTargetDescription target{};
    target.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    description.target_info.color_target_descriptions = &target;
    description.target_info.num_color_targets = 1;
    SDL_GPUGraphicsPipeline* pipeline = SDL_CreateGPUGraphicsPipeline(Graphics::GetDevice(), &description);
    CHECK(pipeline);
    const std::vector<unsigned char> pixels = Draw(pipeline);
    for (int y = 0; y < kSize; y++) {
        for (int x = 0; x < kSize; x++) {
            if (x != y) { // the edge goes through the middle of these
                if (x < y) {
                    CheckPixel(pixels, x, y, {0, 102, 255, 255});
                } else {
                    CheckPixel(pixels, x, y, kBackground);
                }
            }
        }
    }
    SDL_ReleaseGPUGraphicsPipeline(Graphics::GetDevice(), pipeline);
    SDL_ReleaseGPUShader(Graphics::GetDevice(), description.vertex_shader);
    SDL_ReleaseGPUShader(Graphics::GetDevice(), description.fragment_shader);
    CloseGraphics();
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"clear", Clear}, {"triangle", Triangle}};
    return RunCase(cases, argc, argv);
}
