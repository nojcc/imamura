// What the graphics chip's registers say about a draw, in a form that is easier to use. Nothing here draws.
#pragma once

#include <array>
#include <vector>

#include "graphics/list.h"

namespace Imamura::Graphics {

// The numbers of these are the chip's.
enum class Compare { kNever, kAlways, kEqual, kNotEqual, kLess, kLessEqual, kGreater, kGreaterEqual };
enum class Culling { kNothing, kCounterClockwise, kClockwise };
enum class Wrap { kEdge, kBorder, kRepeat, kMirror };
enum class BlendOperation { kAdd, kSubtract, kReverseSubtract, kMinimum, kMaximum };
enum class BlendFactor {
    kZero,
    kOne,
    kSourceColor,
    kOneMinusSourceColor,
    kTargetColor,
    kOneMinusTargetColor,
    kSourceAlpha,
    kOneMinusSourceAlpha,
    kTargetAlpha,
    kOneMinusTargetAlpha,
    kConstantColor,
    kOneMinusConstantColor,
    kConstantAlpha,
    kOneMinusConstantAlpha,
    kSourceAlphaSaturated
};
enum class StencilOperation {
    kKeep,
    kZero,
    kReplace,
    kIncrease,
    kDecrease,
    kInvert,
    kIncreaseAndWrap,
    kDecreaseAndWrap
};

constexpr int kTextureCount = 3;
constexpr int kStageCount = 6;

struct TextureSettings {
    bool isOn; // and used by a stage
    unsigned address;
    unsigned format;
    int width;
    int height;
    int levels; // how many there are, with the full size as the first
    int firstLevel;
    float levelBias;
    bool isSmoothLarger;
    bool isSmoothSmaller;
    bool blendsLevels;
    Wrap wrapX;
    Wrap wrapY;
    int coordinates; // which of the vertex program's three
};

struct BlendSettings {
    BlendOperation operation;
    BlendFactor source;
    BlendFactor target;
};

// One stage of the six that make a pixel's colour, as the registers have it.
struct StageSettings {
    unsigned sources;
    unsigned operands;
    unsigned operations;
    unsigned constant;
    unsigned scales;
};

struct Settings {
    // The pictures drawn to. The first row in memory is the one at the top.
    unsigned colorAddress;
    unsigned depthAddress;
    int width;
    int height;
    bool hasStencil;

    // In pixels, from the lower left corner of the picture
    float viewportX;
    float viewportY;
    float viewportWidth;
    float viewportHeight;
    int scissorX;
    int scissorY;
    int scissorWidth;
    int scissorHeight;

    Culling culling;
    float depthScale;
    float depthOffset;
    bool hasClippingPlane;
    Vector clippingPlane;

    std::array<TextureSettings, kTextureCount> textures;
    std::array<StageSettings, kStageCount> stages;
    unsigned bufferUpdates; // bits 0 to 3 for the colour after the first four stages, 4 to 7 for the alpha
    unsigned bufferColor;

    Compare alphaCompare; // kAlways without an alpha test
    int alphaReference;
    Compare depthCompare; // kAlways without a depth test
    bool writesDepth;
    unsigned colorWrites; // bits for red, green, blue and alpha

    bool hasStencilTest;
    Compare stencilCompare;
    unsigned stencilReference;
    unsigned stencilReadMask;
    unsigned stencilWriteMask;
    StencilOperation stencilFails;
    StencilOperation depthFails;
    StencilOperation bothPass;

    bool isBlending;
    BlendSettings colorBlending;
    BlendSettings alphaBlending;
    unsigned blendColor;
};

// Reads the registers. The result names the features the draw needs that the library does not have; a draw with any
// would not look right.
std::vector<const char*> ReadSettings(const State& state, Settings* settings);

} // namespace Imamura::Graphics
