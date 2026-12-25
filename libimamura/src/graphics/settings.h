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

// What the lighting looks up in a table, in the order the registers have them
enum LightTableUse { kHighlight0, kHighlight1, kSpot, kFresnel, kReflectBlue, kReflectGreen, kReflectRed };

constexpr int kLightCountMaximum = 8;
constexpr int kLightTableUseCount = 7;
constexpr int kSpotTable0 = 8; // each light has one for its cone, and one for how far it reaches
constexpr int kDistanceTable0 = 16;

struct LightTableSettings {
    unsigned isOn;
    unsigned isOneSided; // from 0 to 1 over the whole table, instead of from -1 to 1
    unsigned input;      // which angle, as the registers have it
    float scale;
};

struct LightSettings {
    float highlights[2][3];
    float diffuse[3];
    float ambient[3];
    float place[3]; // as the camera sees it, or the direction to a light that has none
    float spotDirection[3];
    unsigned number; // of the chip's eight
    unsigned isDirectional;
    unsigned isTwoSided;
    unsigned narrowsHighlights[2];
    unsigned hasSpot;
    unsigned hasDistance;
    float distanceBias;
    float distanceScale;
};

struct LightingSettings {
    unsigned lightCount; // 0 when no stage uses the lighting
    LightSettings lights[kLightCountMaximum];
    LightTableSettings tables[kLightTableUseCount];
    float ambient[3];
    unsigned hasBumpMap;
    unsigned bumpTexture;
    unsigned readsBumpDepth; // and does not work it out from the other two parts
    unsigned hidesHighlights; // on the side that faces away from the light
    unsigned setsAlphas[2]; // that of the diffuse light and that of the highlights
};

struct FogSettings {
    unsigned isOn;
    unsigned isTurned; // the table starts with the farthest depth
    float color[3];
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
    LightingSettings lighting;
    FogSettings fog;

    Compare alphaCompare; // kAlways without an alpha test
    int alphaReference;
    Compare depthCompare; // kAlways without a depth test
    bool writesDepth;
    bool usesDepth; // reads or writes the depth picture, or the stencil in it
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
