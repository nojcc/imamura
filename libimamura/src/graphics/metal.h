// Writes programs in Metal's shading language.
#pragma once

#include <string>
#include <vector>

#include "graphics/program.h"

namespace Imamura::Graphics {

// The names of the functions in the texts below
inline constexpr char kMetalVertexFunction[] = "RunVertexProgram";
inline constexpr char kMetalPixelFunction[] = "ColorPixel";

// The data the vertex programs get
struct VertexData {
    std::array<Vector, kConstantCount> constants;
    int integers[4][4];
    unsigned switches;
    float depthScale;
    float depthOffset;
    unsigned hasClippingPlane;
    Vector clippingPlane;
    unsigned firstVertex; // in the vertices of all draws, in numbers of four floats
    unsigned padding[3];
};

// The data the pixel program gets
struct PixelData {
    StageSettings stages[kStageCount];
    unsigned bufferUpdates;
    unsigned bufferColor;
    unsigned coordinates[kTextureCount];
    float levelBiases[kTextureCount];
    unsigned alphaCompare;
    unsigned alphaReference;
    LightingSettings lighting;
    FogSettings fog;
    unsigned lightTables[kLightTableCount]; // where each one starts in the tables of all draws
    unsigned fogTable;
};

// Writes a vertex program. The outputs have a value for each output of the program that is on, in the form of the
// registers after kOutputCount, and the mask says which are on. Of the inputs, only the ones with a bit get a value.
// A program for lit triangles needs separate vertices, and the vertices of all draws in its second buffer.
std::string WriteMetalVertexProgram(const Program& program, unsigned outputMask, const std::vector<unsigned>& outputs,
                                    unsigned inputs, bool isLit);

// Writes the program that gives a pixel its colour. There is one for all draws. The chip has settings in place of
// programs here, and gets them from PixelData.
std::string WriteMetalPixelProgram();

} // namespace Imamura::Graphics
