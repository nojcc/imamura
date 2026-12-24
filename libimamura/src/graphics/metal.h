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
};

// The data the pixel program gets
struct PixelData {
    StageSettings stages[kStageCount];
    unsigned bufferUpdates;
    unsigned bufferColor;
    unsigned texturesOn; // a bit for each
    unsigned coordinates[kTextureCount];
    float levelBiases[kTextureCount];
    unsigned alphaCompare;
    unsigned alphaReference;
};

// Writes a vertex program. The outputs have a value for each output of the program that is on, in the form of the
// registers after kOutputCount, and the mask says which are on. Of the inputs, only the ones with a bit get a value.
std::string WriteMetalVertexProgram(const Program& program, unsigned outputMask, const std::vector<unsigned>& outputs,
                                    unsigned inputs);

// The one program that colours the pixels of every draw
const char* GetMetalPixelProgram();

} // namespace Imamura::Graphics
