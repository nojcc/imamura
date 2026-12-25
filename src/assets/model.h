// Reads the game's models, which start with "cmb ".
#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "assets/textures.h"

namespace Assets {

// The settings are the numbers the graphics chip has for them, not the file's own.
struct Model {
    static constexpr int kLightCurveCount = 6;
    static constexpr int kLightCurveTables[kLightCurveCount] = {0, 1, 6, 5, 4, 3};

    struct Bone {
        int parent; // one before it, or -1
        bool keepsOwnSize; // its parent's size moves it, but does not change how large it is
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
        int kind; // 1 for those of the vertices. With 3 the direction a vertex faces decides, with 4 its place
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

    // How a material takes the light of each pixel
    struct Lighting {
        float emission[4];
        float highlights[2][4];
        unsigned kinds; // these five are registers of the chip
        unsigned off;   // without the bits of the lights
        unsigned signs;
        unsigned inputs;
        unsigned scales;
        unsigned narrowing; // the bits a light's register gets for the material's highlights
        bool reflects;      // the second highlight has the light's colour alone
        int curves[kLightCurveCount]; // for the chip's tables in kLightCurveTables, or -1
    };

    struct Material {
        bool hasPixelLighting;
        bool hasVertexLighting;
        bool hasFog;
        unsigned culling;
        std::vector<TextureUse> textures;
        std::vector<Coordinates> coordinates;
        Lighting lighting;
        float ambient[4];
        float diffuse[4];
        unsigned constants[6]; // red in the lowest byte
        std::vector<Stage> stages;
        unsigned keptStages; // the bits of the register that say which stages' results are kept for later ones
        bool isAlphaTested;
        unsigned alphaReference;
        unsigned alphaFunction;
        bool isDepthTested;
        bool isDepthWritten;
        unsigned depthFunction;
        float depthOffset; // what is added to the depth, which goes from 0 to 1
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

    static constexpr std::size_t kLargestBoneCount = 10; // for a part. The vertex program has no space for more

    // Triangles that move with the same bones
    struct Part {
        int skinning; // 0 for one bone. With 1 each vertex says which bone it moves with, with 2 also how much of each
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
    std::vector<std::array<float, 257>> curves; // from 0 to 1, for the chip's tables. The last one is there twice
    std::vector<Material> materials;
    std::vector<Texture> textures;
    std::vector<Shape> shapes;
    std::vector<Mesh> meshes; // in the order they are drawn
    std::size_t solidCount;   // how many of these, from the first on, the game draws before those of other models
};

// The data is the model alone. Returns why it failed, or an empty string. Every number that leads to something else is
// checked: bones, textures, vertices and indices are there.
std::string ReadModel(std::string_view data, Model& model);

// The vertex that an index of a part names. Parts of a shape share its vertices, so each uses only some of them.
unsigned GetVertex(std::string_view data, const Model::Part& part, unsigned index);

// One of the numbers that a vertex of the model has for an attribute, with the attribute's scale. 0 for one that is not
// present
float GetNumber(std::string_view data, const Model::Attribute& attribute, unsigned vertex, unsigned number);

} // namespace Assets
