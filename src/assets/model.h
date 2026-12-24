// Reads the game's models, which start with "cmb ".
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "assets/textures.h"

namespace Assets {

// The settings are the numbers the graphics chip has for them, not the file's own.
struct Model {
    struct Bone {
        int parent; // one before it, or -1
        float scale[3];
        float rotation[3];
        float translation[3];
    };

    struct TextureUse {
        int texture;
        unsigned smallFilter; // for a texture that is drawn smaller than it is, 0 to 5
        unsigned largeFilter; // 0 or 1
        unsigned wrapX;
        unsigned wrapY;
        float levelBias;
        unsigned borderColor; // red in the lowest byte
    };

    // Where the coordinates for a texture come from, and what is done to them
    struct Coordinates {
        int set;  // of the vertices' three
        int kind; // 1 for those of the vertices. With 3 the direction a vertex faces decides
        float scale[2];
        float translation[2];
        float rotation;
    };

    // Four registers of a colour stage, and which of the material's constants it gets
    struct Stage {
        unsigned sources;
        unsigned operands;
        unsigned operations;
        unsigned scales;
        int constant;
    };

    struct Material {
        bool hasPixelLighting;
        bool hasVertexLighting;
        bool hasFog;
        bool hasDepthOffset;
        bool hasStageBuffer; // a stage changes what later ones can use
        unsigned culling;
        std::vector<TextureUse> textures;
        std::vector<Coordinates> coordinates;
        float ambient[4];
        float diffuse[4];
        unsigned constants[6]; // red in the lowest byte
        std::vector<Stage> stages;
        bool isAlphaTested;
        unsigned alphaReference;
        unsigned alphaFunction;
        bool isDepthTested;
        bool isDepthWritten;
        unsigned depthFunction;
        bool isBlended;
        unsigned blending;   // the register: equations and factors
        unsigned blendColor; // red in the lowest byte
    };

    enum AttributeNumber { kPosition, kNormal, kTangent, kColor, kCoordinates0, kBones = 7, kWeights, kAttributeCount };
    struct Attribute {
        bool isPresent;
        bool isConstant;    // all vertices have the same value
        std::size_t offset; // of the first vertex's, from the start of the model
        unsigned type;      // 0 signed byte, 1 byte, 2 short, 3 float
        unsigned count;     // of numbers for a vertex
        float scale;
        float constant[4];
    };

    // Triangles that move with the same bones
    struct Part {
        int skinning; // 0 for one bone
        std::vector<int> bones;
        std::size_t indexOffset; // from the start of the model
        unsigned indexCount;
        bool hasWideIndices; // 2 bytes each and not 1
        unsigned vertexCount; // one more than the largest index
    };
    struct Shape {
        Attribute attributes[kAttributeCount];
        unsigned weightCount;
        std::vector<Part> parts;
    };

    struct Mesh {
        int shape;
        int material;
    };

    std::string name;
    std::vector<Bone> bones;
    std::vector<Material> materials;
    std::vector<Texture> textures;
    std::vector<Shape> shapes;
    std::vector<Mesh> meshes; // in the order they are drawn
};

// The data is the model alone. Returns why it failed, or an empty string. Every number that leads to something else is
// checked: bones, textures, vertices and indices are there.
std::string ReadModel(std::string_view data, Model& model);

} // namespace Assets
