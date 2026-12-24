#include "graphics/settings.h"

#include <algorithm>

#include "imamura/commands.h"

namespace Imamura::Graphics {
namespace {

constexpr unsigned kStages[kStageCount] = {kStage0, kStage1, kStage2, kStage3, kStage4, kStage5};
constexpr unsigned kTextures[kTextureCount] = {kTexture0, kTexture1, kTexture2};
constexpr unsigned kTextureFormats[kTextureCount] = {kTexture0Format, kTexture1Format, kTexture2Format};

unsigned GetBits(unsigned value, int first, int count) {
    return value >> first & ((1u << count) - 1);
}

int GetSignedBits(unsigned value, int first, int count) {
    const int bits = static_cast<int>(GetBits(value, first, count));
    return bits >= 1 << (count - 1) ? bits - (1 << count) : bits;
}

// How many of its three sources an operation of a stage uses.
int CountSources(unsigned operation) {
    switch (operation) {
        case 0: return 1;                         // one source as it is
        case 4: case 8: case 9: return 3;         // between two by a third, times and plus, plus and times
        default: return 2;
    }
}

void ReadPicture(const State& state, Settings* settings) {
    const auto& registers = state.registers;
    settings->colorAddress = registers[kColorAddress] * 8;
    settings->depthAddress = registers[kDepthAddress] * 8;
    settings->width = static_cast<int>(GetBits(registers[kPictureSize], 0, 11));
    settings->height = static_cast<int>(GetBits(registers[kPictureSize], 12, 10)) + 1;
    settings->hasStencil = GetBits(registers[kDepthFormat], 0, 2) == 3;

    settings->viewportX = static_cast<float>(GetSignedBits(registers[kViewportCorner], 0, 10));
    settings->viewportY = static_cast<float>(GetSignedBits(registers[kViewportCorner], 16, 10));
    settings->viewportWidth = 2 * ReadFloat24(registers[kViewportHalfWidth] & 0xFFFFFF);
    settings->viewportHeight = 2 * ReadFloat24(registers[kViewportHalfWidth + 2] & 0xFFFFFF);
    int left = 0;
    int bottom = 0;
    int right = settings->width;
    int top = settings->height;
    if (GetBits(registers[kScissor], 0, 2) == 3) {
        left = static_cast<int>(GetBits(registers[kScissor + 1], 0, 10));
        bottom = static_cast<int>(GetBits(registers[kScissor + 1], 16, 10));
        right = std::min(right, static_cast<int>(GetBits(registers[kScissor + 2], 0, 10)) + 1);
        top = std::min(top, static_cast<int>(GetBits(registers[kScissor + 2], 16, 10)) + 1);
    }
    settings->scissorX = left;
    settings->scissorY = bottom;
    settings->scissorWidth = std::max(0, right - left);
    settings->scissorHeight = std::max(0, top - bottom);

    const unsigned culling = GetBits(registers[kCulling], 0, 2);
    settings->culling = culling == 1   ? Culling::kCounterClockwise
                        : culling == 2 ? Culling::kClockwise
                                       : Culling::kNothing;
    settings->depthScale = ReadFloat24(registers[kDepthScale] & 0xFFFFFF);
    settings->depthOffset = ReadFloat24(registers[kDepthOffset] & 0xFFFFFF);
    settings->hasClippingPlane = registers[kClipping] & 1;
    for (int i = 0; i < 4; i++) {
        settings->clippingPlane[i] = ReadFloat24(registers[kClipping + 1 + i] & 0xFFFFFF);
    }
}

void ReadTextures(const State& state, Settings* settings) {
    const auto& registers = state.registers;
    for (int i = 0; i < kTextureCount; i++) {
        const unsigned* values = &registers[kTextures[i]];
        const unsigned parameters = values[2];
        TextureSettings& texture = settings->textures[i];
        texture.isOn = registers[kTexturesOn] >> i & 1;
        texture.width = static_cast<int>(GetBits(values[1], 16, 11));
        texture.height = static_cast<int>(GetBits(values[1], 0, 11));
        texture.isSmoothLarger = GetBits(parameters, 1, 1);
        texture.isSmoothSmaller = GetBits(parameters, 2, 1);
        texture.blendsLevels = GetBits(parameters, 24, 1);
        texture.wrapY = static_cast<Wrap>(GetBits(parameters, 8, 2));
        texture.wrapX = static_cast<Wrap>(GetBits(parameters, 12, 2));
        texture.levelBias = static_cast<float>(GetSignedBits(values[3], 0, 13)) / 256;
        texture.levels = static_cast<int>(GetBits(values[3], 16, 4)) + 1;
        texture.firstLevel = std::min(static_cast<int>(GetBits(values[3], 24, 4)), texture.levels - 1);
        texture.address = (values[4] & 0xFFFFFFF) * 8;
        texture.format = GetBits(registers[kTextureFormats[i]], 0, 4);
        texture.coordinates = i == 2 && GetBits(registers[kTexturesOn], 13, 1) ? 1 : i;
    }
}

void ReadStages(const State& state, Settings* settings) {
    const auto& registers = state.registers;
    for (int i = 0; i < kStageCount; i++) {
        const unsigned* values = &registers[kStages[i]];
        settings->stages[i] = {values[0], values[1], values[2], values[3], values[4]};
    }
    settings->bufferUpdates = GetBits(registers[kStageBuffer], 8, 8);
    settings->bufferColor = registers[kStageBufferColor];
}

void ReadTests(const State& state, Settings* settings) {
    const auto& registers = state.registers;
    const unsigned alpha = registers[kAlphaTest];
    settings->alphaCompare = alpha & 1 ? static_cast<Compare>(GetBits(alpha, 4, 3)) : Compare::kAlways;
    settings->alphaReference = static_cast<int>(GetBits(alpha, 8, 8));

    const unsigned depth = registers[kDepthTest];
    settings->depthCompare = depth & 1 ? static_cast<Compare>(GetBits(depth, 4, 3)) : Compare::kAlways;
    settings->writesDepth = GetBits(depth, 12, 1) && registers[kDepthWrite] != 0;
    settings->colorWrites = registers[kColorWrite] != 0 ? GetBits(depth, 8, 4) : 0;

    const unsigned stencil = registers[kStencilTest];
    const unsigned operations = registers[kStencilOperations];
    settings->hasStencilTest = stencil & 1 && settings->hasStencil;
    settings->stencilCompare = static_cast<Compare>(GetBits(stencil, 4, 3));
    settings->stencilWriteMask = registers[kDepthWrite] != 0 ? GetBits(stencil, 8, 8) : 0;
    settings->stencilReference = GetBits(stencil, 16, 8);
    settings->stencilReadMask = GetBits(stencil, 24, 8);
    settings->stencilFails = static_cast<StencilOperation>(GetBits(operations, 0, 3));
    settings->depthFails = static_cast<StencilOperation>(GetBits(operations, 4, 3));
    settings->bothPass = static_cast<StencilOperation>(GetBits(operations, 8, 3));

    const unsigned blending = registers[kBlending];
    const auto readFactor = [&](int first) {
        return static_cast<BlendFactor>(std::min(GetBits(blending, first, 4), 14u));
    };
    settings->isBlending = GetBits(registers[kColorOperation], 8, 1);
    settings->colorBlending = {static_cast<BlendOperation>(std::min(GetBits(blending, 0, 3), 4u)), readFactor(16),
                               readFactor(20)};
    settings->alphaBlending = {static_cast<BlendOperation>(std::min(GetBits(blending, 8, 3), 4u)), readFactor(24),
                               readFactor(28)};
    settings->blendColor = registers[kBlendColor];
}

// Which sources the stages use, as a bit for each of the chip's 16.
unsigned FindSources(const Settings& settings) {
    unsigned used = 0;
    for (const StageSettings& stage : settings.stages) {
        for (int shift : {0, 16}) { // the colour and the alpha
            const int count = CountSources(GetBits(stage.operations, shift, 4));
            for (int i = 0; i < count; i++) {
                used |= 1u << GetBits(stage.sources, shift + 4 * i, 4);
            }
        }
    }
    return used;
}

} // namespace

std::vector<const char*> ReadSettings(const State& state, Settings* settings) {
    *settings = {};
    ReadPicture(state, settings);
    ReadTextures(state, settings);
    ReadStages(state, settings);
    ReadTests(state, settings);

    const auto& registers = state.registers;
    const unsigned sources = FindSources(*settings);
    std::vector<const char*> missing;
    const auto needs = [&](bool isNeeded, const char* feature) {
        if (isNeeded) {
            missing.push_back(feature);
        }
    };
    needs(GetBits(registers[kStageBuffer], 0, 3) != 0, "fog");
    needs(sources & 0b110, "the lighting of each pixel");
    needs(sources & 1 << 6, "procedural textures");
    needs(GetBits(registers[kGeometryStage], 0, 2) != 0, "geometry programs");
    needs(GetBits(registers[kDepthKind], 0, 1) == 0, "depth times w");
    needs(GetBits(registers[kColorOperation], 0, 2) != 0, "gas and shadow pictures");
    needs(!settings->isBlending && GetBits(registers[kLogicOperation], 0, 4) != 3, "logic operations");
    needs(GetBits(registers[kColorFormat], 16, 3) != 0, "pictures of other formats than RGBA8");
    needs(GetBits(registers[kScissor], 0, 2) == 1, "a scissor that keeps what is outside");
    for (int i = 0; i < kTextureCount; i++) {
        TextureSettings& texture = settings->textures[i];
        texture.isOn = texture.isOn && sources & 1u << (3 + i);
        if (texture.isOn) {
            needs(texture.wrapX == Wrap::kBorder || texture.wrapY == Wrap::kBorder, "borders of textures");
            needs(i == 0 && GetBits(registers[kTexture0 + 2], 28, 3) != 0, "cube, shadow and projected textures");
        }
    }
    return missing;
}

} // namespace Imamura::Graphics
