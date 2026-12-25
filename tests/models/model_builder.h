// Builds models of the game's format, and a vertex program for them, for tests.
#pragma once

#include <bit>
#include <string>
#include <vector>

#include "../assets/texture_builder.h"
#include "shader_builder.h"

struct MadeVertex {
    float position[3];
    int coordinates[2]; // 100 for the far end of the texture
    int color[4] = {255, 255, 255, 255};
    int bones[2] = {0, 0}; // of those of its shape, when that has several
    int weights[2] = {100, 0};
};

struct MadeShape {
    std::vector<int> bones = {0};
    std::vector<MadeVertex> vertices;
    std::vector<int> indices;
    bool hasColors = false;
    bool hasWideIndices = false;
    int skinning = 0;
};

// A rectangle that faces the viewer
inline MadeShape MakeRectangle(float left, float bottom, float right, float top, float z = 0, int bone = 0) {
    return {{bone},
            {{{left, bottom, z}, {0, 0}}, {{right, bottom, z}, {100, 0}}, {{right, top, z}, {100, 100}},
             {{left, top, z}, {0, 100}}},
            {0, 1, 2, 0, 2, 3}};
}

struct MadeBone {
    int parent = -1;
    float scale = 1;
    float x = 0, y = 0, z = 0;
    float rotation[3] = {0, 0, 0};
    bool keepsOwnSize = false;
};

// The numbers are the ones the game's files have.
struct MadeTextureUse {
    int texture = 0;
    int kind = 1;
    float scale[2] = {1, 1};
    float translation[2] = {0, 0};
    float rotation = 0;
    unsigned filter = 0x2600;
};

struct MadeStage {
    unsigned operation = 0x1E01;                        // takes the first source
    unsigned sources[3] = {0x8577, 0x8577, 0x8577};     // the vertices' colour
    unsigned alphaOperation = 0x1E01;
    unsigned alphaSources[3] = {0x8577, 0x8577, 0x8577};
    unsigned buffer = 0x8579;
    unsigned constant = 0;
    unsigned alphaBuffer = 0x8579;
};

// What a table of the lighting has for a material
struct MadeTable {
    int curve = -1;
    unsigned input = 0x62A0;
    float scale = 1;
    bool isOneSided = true;
};

struct MadeLighting {
    bool isOn = false;
    unsigned emission = 0; // colours with red in the lowest byte
    unsigned highlights[2] = {0xFFFFFFFF, 0xFFFFFFFF};
    unsigned bumpTexture = 0x84C0;
    unsigned bumpKind = 0x62C8;
    bool findsBumpDepth = false;
    unsigned kind = 0x62B0;
    unsigned fresnel = 0x62C0;
    // Hides highlights from behind, the first two tables, narrows each highlight, and the tables of the reflection
    bool switches[6] = {};
    MadeTable tables[6];
};

// A point of a curve, and how steep it is on both sides
struct MadeKey {
    int place;
    float value;
    float before;
    float after;
};

struct MadeMaterial {
    MadeLighting lighting;
    unsigned diffuse = 0xFFFFFFFF; // red in the lowest byte
    std::vector<MadeTextureUse> textures;
    std::vector<MadeStage> stages = {{}};
    unsigned constants[6] = {};
    int sides = 1;
    bool hasFog = false;
    bool hasVertexLighting = false;
    int depthOffset = 0;
    bool isDepthTested = true;
    bool isDepthWritten = false;
    bool isBlended = false;
    unsigned factors[2] = {0x302, 0x303};
};

struct MadeMesh {
    int shape;
    int material;
};

struct ModelBuilder {
    std::string name = "title_logo";
    std::vector<MadeBone> bones = {{}};
    std::vector<MadeTexture> textures;
    std::vector<std::vector<MadeKey>> curves;
    std::vector<MadeMaterial> materials;
    std::vector<MadeShape> shapes;
    std::vector<MadeMesh> meshes;
    int solidCount = 0;

    std::string Build() const {
        Bytes file;
        file.PutText(0, "cmb ");
        file.Put32(0x08, 10);
        file.PutText(0x10, name);
        file.Put32(0x44, 0);
        AddBones(file);
        AddMaterials(file);
        AddCurves(file);
        AddTextures(file);
        AddMeshes(file);
        file.Align(0x80);
        file.Put32(0x44, file.Size());
        for (const MadeTexture& texture : textures) {
            file.data += texture.pixels;
        }
        file.Put32(0x04, file.Size());
        return file.data;
    }

private:
    static void PutFloat(Bytes& file, std::size_t offset, float value) {
        file.Put32(offset, std::bit_cast<unsigned>(value));
    }

    // Starts a block at the end, and says where it is in the file's header.
    static std::size_t Start(Bytes& file, std::size_t field, const char* magic) {
        file.Align(4);
        const std::size_t block = file.Size();
        file.Put32(field, block);
        file.PutText(block, magic);
        return block;
    }

    void AddBones(Bytes& file) const {
        const std::size_t block = Start(file, 0x24, "skl ");
        file.Put32(block + 8, bones.size());
        file.Put32(block + 12, 2);
        for (std::size_t i = 0; i < bones.size(); i++) {
            const MadeBone& bone = bones[i];
            const std::size_t entry = block + 0x10 + 0x2C * i;
            file.Put16(entry, static_cast<unsigned>(i) | (bone.keepsOwnSize ? 0x1000 : 0));
            file.Put16(entry + 2, static_cast<unsigned>(bone.parent) & 0xFFFF);
            const float values[] = {bone.scale, bone.scale, bone.scale, bone.rotation[0], bone.rotation[1],
                                    bone.rotation[2], bone.x, bone.y, bone.z};
            for (int j = 0; j < 9; j++) {
                PutFloat(file, entry + 4 + 4 * j, values[j]);
            }
            file.Put32(entry + 0x28, 0);
        }
    }

    void AddCurves(Bytes& file) const {
        const std::size_t block = Start(file, 0x38, "luts");
        file.Put32(block + 8, curves.size());
        file.Put32(block + 12 + 4 * curves.size(), 0);
        for (std::size_t i = 0; i < curves.size(); i++) {
            const std::size_t curve = file.Size();
            file.Put32(block + 0x10 + 4 * i, curve - block);
            file.Put16(curve, 2);
            file.Put16(curve + 2, static_cast<unsigned>(curves[i].size()));
            file.Put32(curve + 12, 0);
            for (const MadeKey& key : curves[i]) {
                const std::size_t entry = file.Size();
                file.Put32(entry, static_cast<unsigned>(key.place));
                PutFloat(file, entry + 4, key.value);
                PutFloat(file, entry + 8, key.before);
                PutFloat(file, entry + 12, key.after);
            }
        }
    }

    static void AddLighting(Bytes& file, std::size_t entry, const MadeLighting& lighting) {
        file.Put(entry, lighting.isOn, 1);
        file.Put32(entry + 0xA0, lighting.emission);
        file.Put32(entry + 0xAC, lighting.highlights[0]);
        file.Put32(entry + 0xB0, lighting.highlights[1]);
        file.Put16(entry + 0xDC, lighting.bumpTexture);
        file.Put16(entry + 0xDE, lighting.bumpKind);
        file.Put(entry + 0xE0, !lighting.findsBumpDepth, 1);
        file.Put16(entry + 0xE4, lighting.kind);
        file.Put16(entry + 0xE8, lighting.fresnel);
        for (int i = 0; i < 6; i++) {
            file.Put(entry + 0xEA + i, lighting.switches[i], 1);
            const MadeTable& table = lighting.tables[i];
            const std::size_t use = entry + 0xF0 + 8 * i;
            file.Put(use, table.isOneSided, 1);
            file.Put(use + 1, table.curve & 0xFF, 1);
            file.Put16(use + 2, table.input);
            PutFloat(file, use + 4, table.scale);
        }
    }

    void AddMaterials(Bytes& file) const {
        const std::size_t block = Start(file, 0x2C, "mats");
        file.Put32(block + 8, materials.size());
        std::vector<MadeStage> stages;
        for (std::size_t i = 0; i < materials.size(); i++) {
            const MadeMaterial& material = materials[i];
            const std::size_t entry = block + 12 + 0x16C * i;
            file.Put32(entry + 0x168, 0);
            AddLighting(file, entry, material.lighting);
            file.Put(entry + 1, material.hasVertexLighting, 1);
            file.Put(entry + 2, material.hasFog, 1);
            file.Put(entry + 4, material.sides, 1);
            file.Put(entry + 5, material.depthOffset != 0, 1);
            file.Put16(entry + 6, static_cast<unsigned>(material.depthOffset) & 0xFFFF);
            file.Put32(entry + 8, material.textures.size());
            file.Put32(entry + 12, material.textures.size());
            for (std::size_t j = 0; j < material.textures.size(); j++) {
                const MadeTextureUse& use = material.textures[j];
                const std::size_t texture = entry + 0x10 + 0x18 * j;
                const unsigned values[] = {static_cast<unsigned>(use.texture), 0, use.filter, use.filter & 0x2601,
                                           0x2901, 0x2901};
                for (int k = 0; k < 6; k++) {
                    file.Put16(texture + 2 * k, values[k]);
                }
                const std::size_t coordinates = entry + 0x58 + 0x18 * j;
                file.Put(coordinates + 2, use.kind, 1);
                const float numbers[] = {use.scale[0], use.scale[1], use.translation[0], use.translation[1],
                                         use.rotation};
                for (int k = 0; k < 5; k++) {
                    PutFloat(file, coordinates + 4 + 4 * k, numbers[k]);
                }
            }
            file.Put32(entry + 0xA4, 0xFFFFFFFF);
            file.Put32(entry + 0xA8, material.diffuse);
            for (int j = 0; j < 6; j++) {
                file.Put32(entry + 0xB4 + 4 * j, material.constants[j]);
            }
            file.Put32(entry + 0x120, material.stages.size());
            for (std::size_t j = 0; j < material.stages.size(); j++) {
                file.Put16(entry + 0x124 + 2 * j, static_cast<unsigned>(stages.size()));
                stages.push_back(material.stages[j]);
            }
            file.Put16(entry + 0x132, 0x207);
            file.Put(entry + 0x134, material.isDepthTested, 1);
            file.Put(entry + 0x135, material.isDepthWritten, 1);
            file.Put16(entry + 0x136, 0x201);
            file.Put(entry + 0x138, material.isBlended, 1);
            file.Put16(entry + 0x13C, material.factors[0]);
            file.Put16(entry + 0x13E, material.factors[1]);
            file.Put32(entry + 0x140, 0x8006);
            file.Put16(entry + 0x144, 1);
            file.Put32(entry + 0x148, 0x8006);
            PutFloat(file, entry + 0x158, 1);
        }
        for (const MadeStage& stage : stages) {
            const std::size_t entry = file.Size();
            const unsigned values[] = {stage.operation, stage.alphaOperation, 1, 1, stage.buffer, stage.alphaBuffer,
                                       stage.sources[0], stage.sources[1], stage.sources[2], 0x300, 0x300, 0x300,
                                       stage.alphaSources[0], stage.alphaSources[1], stage.alphaSources[2],
                                       0x302, 0x302, 0x302, stage.constant, 0};
            for (std::size_t j = 0; j < std::size(values); j++) {
                file.Put16(entry + 2 * j, values[j]);
            }
        }
    }

    void AddTextures(Bytes& file) const {
        const std::size_t block = Start(file, 0x30, "tex ");
        file.Put32(block + 8, textures.size());
        std::size_t offset = 0;
        for (std::size_t i = 0; i < textures.size(); i++) {
            const MadeTexture& texture = textures[i];
            const std::size_t entry = block + 12 + 0x24 * i;
            file.Put32(entry, texture.pixels.size());
            file.Put16(entry + 0x04, texture.levels);
            file.Put16(entry + 0x08, texture.width);
            file.Put16(entry + 0x0A, texture.height);
            file.Put16(entry + 0x0C, texture.format);
            file.Put16(entry + 0x0E, texture.type);
            file.Put32(entry + 0x10, offset);
            file.Put(entry + 0x23, 0, 1);
            file.PutText(entry + 0x14, texture.name);
            offset += texture.pixels.size();
        }
    }

    void AddMeshes(Bytes& file) const {
        const std::size_t block = Start(file, 0x34, "sklm");
        file.Put32(block + 8, 0x10);
        file.PutText(block + 0x10, "mshs");
        file.Put32(block + 0x18, meshes.size());
        file.Put32(block + 0x1C, static_cast<unsigned>(solidCount));
        for (std::size_t i = 0; i < meshes.size(); i++) {
            const std::size_t entry = block + 0x20 + 12 * i;
            file.Put32(entry + 8, 0);
            file.Put16(entry, meshes[i].shape);
            file.Put(entry + 2, meshes[i].material, 1);
        }

        const std::size_t list = file.Size();
        file.Put32(block + 12, list - block);
        file.PutText(list, "shp ");
        file.Put32(list + 8, shapes.size());
        file.Put32(list + 12, 0);
        for (std::size_t i = 0; i < shapes.size(); i++) {
            file.Put16(list + 0x10 + 2 * i, 0);
        }
        // What the attributes of all shapes have, in the order of the vertex program's inputs
        std::string arrays[9];
        std::string indices;
        for (std::size_t i = 0; i < shapes.size(); i++) {
            file.Align(4);
            file.Put16(list + 0x10 + 2 * i, static_cast<unsigned>(file.Size() - list));
            AddShape(file, shapes[i], arrays, indices);
        }

        const std::size_t vertices = Start(file, 0x3C, "vatr");
        file.Put32(vertices + 0x50, 0);
        for (int i = 0; i < 9; i++) {
            file.Align(4);
            file.Put32(vertices + 0x0C + 8 * i, arrays[i].size());
            file.Put32(vertices + 0x10 + 8 * i, file.Size() - vertices);
            file.data += arrays[i];
        }
        file.Align(4);
        file.Put32(0x40, file.Size());
        file.data += indices;
    }

    static void AddAttribute(Bytes& file, std::size_t entry, std::string& array, unsigned type, float scale,
                             const std::string& values) {
        file.Put32(entry, array.size());
        PutFloat(file, entry + 4, scale);
        file.Put16(entry + 8, type);
        array += values;
    }

    static void AddShape(Bytes& file, const MadeShape& shape, std::string (&arrays)[9], std::string& indices) {
        const std::size_t block = file.Size();
        file.PutText(block, "sepd");
        file.Put32(block + 0x124, 0);
        file.Put16(block + 8, 1);
        const bool hasBones = shape.bones.size() > 1;
        const bool hasWeights = hasBones && shape.skinning == 2;
        const int boneCount = hasWeights ? 2 : 1; // for a vertex
        file.Put16(block + 10, 1 << 0 | 1 << 1 | (shape.hasColors ? 1 << 3 : 0) | 1 << 4 | (hasBones ? 1 << 7 : 0) |
                                   (hasWeights ? 1 << 8 : 0));
        file.Put16(block + 0x120, boneCount);
        Bytes positions, colors, coordinates, bones, weights;
        for (const MadeVertex& vertex : shape.vertices) {
            for (const float value : vertex.position) {
                PutFloat(positions, positions.Size(), value);
            }
            for (const int value : vertex.color) {
                colors.Put(colors.Size(), value, 1);
            }
            for (const int value : vertex.coordinates) {
                coordinates.Put16(coordinates.Size(), static_cast<unsigned>(value) & 0xFFFF);
            }
            for (int i = 0; i < boneCount; i++) {
                bones.Put(bones.Size(), vertex.bones[i], 1);
                weights.Put(weights.Size(), vertex.weights[i], 1);
            }
        }
        const auto getEntry = [&](int attribute) { return block + 0x24 + 0x1C * attribute; };
        AddAttribute(file, getEntry(0), arrays[0], 0x1406, 1, positions.data);
        AddAttribute(file, getEntry(1), arrays[1], 0x1406, 1, "");
        file.Put16(getEntry(1) + 10, 1); // all face the viewer
        PutFloat(file, getEntry(1) + 12 + 8, 1);
        if (shape.hasColors) {
            AddAttribute(file, getEntry(3), arrays[3], 0x1401, 1 / 255.f, colors.data);
        }
        AddAttribute(file, getEntry(4), arrays[4], 0x1402, 0.01f, coordinates.data);
        if (hasBones) {
            AddAttribute(file, getEntry(7), arrays[7], 0x1401, 1, bones.data);
        }
        if (hasWeights) {
            AddAttribute(file, getEntry(8), arrays[8], 0x1401, 0.01f, weights.data);
        }

        const std::size_t part = file.Size();
        file.Put16(block + 0x124, static_cast<unsigned>(part - block));
        file.PutText(part, "prms");
        file.Put16(part + 0x0C, shape.skinning);
        file.Put16(part + 0x0E, static_cast<unsigned>(shape.bones.size()));
        file.Put32(part + 0x10, 0x18);
        for (std::size_t i = 0; i < shape.bones.size(); i++) {
            file.Put16(part + 0x18 + 2 * i, static_cast<unsigned>(shape.bones[i]));
        }
        file.Align(4);
        const std::size_t triangles = file.Size();
        file.Put32(part + 0x14, static_cast<unsigned>(triangles - part));
        file.PutText(triangles, "prm ");
        file.Put32(triangles + 0x10, shape.hasWideIndices ? 0x1403 : 0x1401);
        file.Put16(triangles + 0x14, static_cast<unsigned>(shape.indices.size()));
        indices.resize((indices.size() + 1) / 2 * 2);
        file.Put16(triangles + 0x16, static_cast<unsigned>(indices.size() / 2));
        for (const int index : shape.indices) {
            indices.push_back(static_cast<char>(index));
            if (shape.hasWideIndices) {
                indices.push_back(static_cast<char>(index >> 8));
            }
        }
    }
};

// A vertex program that takes what the game's one takes from the same registers, but only what the tests need: up to two
// bones for a vertex, the camera, a colour, the first light, and the coordinates of the first texture, also when they are
// made from the position. Everything faces the viewer.
inline std::string BuildModelShader() {
    ShaderBuilder builder;
    builder.AddOutput(0, 0, 0xF);
    builder.AddOutput(2, 1, 0xF);
    builder.AddOutput(3, 2, 0x3);
    builder.AddOutput(1, 3, 0xF);
    builder.AddOutput(8, 4, 0x7);
    builder.SetConstant(93, 0, 0x3F0000, 0x400000, 0x408000); // 0, 1, 2, 3
    builder.SetConstant(94, 0x3E0000, 0x410000, 0x3847AE, 0); // a half, 4, a hundredth
    const auto transform = [&](int target, int first, int source, int address = 0) {
        const char* parts[] = {"x", "y", "z"};
        for (int i = 0; i < 3; i++) {
            builder.Add(kDot4, ToTemporary(target, parts[i]), Constant(first + i, "xyzw", address), Temporary(source));
        }
        builder.Add(kMove, ToTemporary(target, "w"), Constant(93, "y"));
    };
    // Like the game's program, this also scales the 1 that comes after the three numbers.
    builder.Add(kMultiply, ToTemporary(0), Constant(90, "x"), Input(0));

    // Which bones move the vertex, and how much of each
    builder.Add(kMove, ToTemporary(7), Constant(93, "x"));
    builder.Add(kMove, ToTemporary(8), Constant(93, "yx"));
    const int several = builder.GetPosition();
    builder.AddFlowNumber(kIfSwitch, 2, 0);
    builder.Add(kMultiply, ToTemporary(7), Constant(93, "w"), Input(7));
    builder.SetDestination(several, builder.GetPosition());
    const int weighted = builder.GetPosition();
    builder.AddFlowNumber(kIfSwitch, 3, 0);
    builder.Add(kMultiply, ToTemporary(8), Constant(94, "z"), Input(8));
    builder.SetDestination(weighted, builder.GetPosition());
    builder.Add(kMoveAddress, ToTemporary(0, "xy"), Temporary(7));
    transform(1, 20, 0, 1);
    transform(9, 20, 0, 2);
    builder.Add(kMultiply, ToTemporary(1), Temporary(8, "x"), Temporary(1));
    builder.Add(kMultiply, ToTemporary(9), Temporary(8, "y"), Temporary(9));
    builder.Add(kAdd, ToTemporary(1), Temporary(1), Temporary(9));

    transform(2, 4, 1);
    const char* parts[] = {"x", "y", "z", "w"};
    for (int i = 0; i < 4; i++) {
        builder.Add(kDot4, Output(0, parts[i]), Constant(i), Temporary(2));
    }
    builder.Add(kMove, Output(3), Constant(93, "xxxy"));
    builder.Add(kMove, Output(4), -Temporary(2));
    const int branch = builder.GetPosition();
    builder.AddFlowNumber(kIfSwitch, 5, 0);
    builder.Add(kMultiply, Output(1), Constant(90, "z"), Input(3));
    const int otherwise = builder.GetPosition();
    builder.Add(kMove, Output(1), Constant(8));
    builder.SetDestination(branch, otherwise, 1);

    // The light's colour by how much the surface is turned to it, and the light from everywhere
    const int unlit = builder.GetPosition();
    builder.AddFlowNumber(kIfSwitch, 9, 0);
    builder.Add(kMove, ToTemporary(4), Constant(75, "x"));
    builder.Add(kMultiply, ToTemporary(4), Constant(77, "z"), Temporary(4));
    builder.Add(kMultiply, ToTemporary(4), Constant(78), Temporary(4));
    builder.Add(kMultiply, ToTemporary(4), Constant(8), Temporary(4));
    builder.Add(kMove, ToTemporary(5), Constant(74));
    builder.Add(kMultiply, ToTemporary(5), Constant(9), Temporary(5));
    builder.Add(kAdd, Output(1), Temporary(4), Temporary(5));
    builder.SetDestination(unlit, builder.GetPosition());

    builder.Add(kMultiply, ToTemporary(3, "xy"), Constant(91, "x"), Input(4));
    builder.Add(kMove, ToTemporary(3, "zw"), Constant(93, "xxxy"));
    builder.Add(kMove, ToTemporary(5), Constant(93, "x"));
    builder.Add(kMove, ToTemporary(6), Constant(92));
    builder.Add(kMove, ToTemporary(7), Constant(94, "y"));
    builder.AddCompare(0, 0, Temporary(6), Temporary(7));
    const int given = builder.GetPosition();
    builder.AddFlowIf(kIf, kFirst, true, false, 0);
    transform(3, 70, 2);
    builder.Add(kMove, ToTemporary(5), Constant(94, "x"));
    builder.SetDestination(given, builder.GetPosition());
    builder.Add(kDot4, ToTemporary(4, "x"), Constant(10), Temporary(3));
    builder.Add(kDot4, ToTemporary(4, "y"), Constant(11), Temporary(3));
    builder.Add(kAdd, Output(2, "xy"), Temporary(4), Temporary(5));
    builder.AddFlow(kEnd);
    const std::vector<unsigned char> file = builder.Build();
    return {file.begin(), file.end()};
}
