#include "models/commands.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "imamura/texture.h"
#include "imamura/video.h"

namespace Models {
namespace {

using namespace Imamura;
using Assets::Model;

// The constants of the vertex program, by what they hold
enum Constant {
    kProjection = 0,
    kView = 4,
    kDiffuse = 8,
    kAmbient = 9,
    kCoordinates0 = 10, // four rows. The other two have three each
    kCoordinates1 = 14,
    kCoordinates2 = 17,
    kBones = 20,
    kViewBack = 70, // from what the camera sees to the scene, four rows
    kEvenLight = 74,
    kLightsOn = 75, // four at most, and then what kind each is
    kFirstLight = 77, // its direction, colour and even part, and then the next one's
    kSets = 89,   // which of the vertices' coordinates each texture takes, then the kind of vertices: 0 for a model's
    kScales = 90, // of the position, normal and colour, then of the coordinates; last how many bones a vertex has
    kKinds = 92   // how the coordinates of each texture are made
};

// And its switches
enum Switch {
    kHasTangents = 1 << 0,
    kHasTextures = 1 << 1,
    kHasSeveralBones = 1 << 2, // each vertex says which
    kHasWeights = 1 << 3,      // and how much of each
    kHasColors = 1 << 5,
    kHasCoordinates0 = 1 << 6, // then those of the other two
    kHasVertexLighting = 1 << 9,
    kHasPixelLighting = 1 << 10
};

constexpr int kVertexLightCount = 4;
constexpr unsigned kStages[] = {kStage0, kStage1, kStage2, kStage3, kStage4, kStage5};
constexpr unsigned kTypeSizes[] = {1, 1, 2, 4};

void WritePicture(CommandWriter& writer) {
    writer.Write(Imamura::kColorAddress, Models::kColorAddress / 8);
    writer.Write(Imamura::kDepthAddress, Models::kDepthAddress / 8);
    writer.Write(Imamura::kPictureSize, kPictureWidth | (kPictureHeight - 1) << 12 | 1 << 24);
    writer.Write(kColorFormat, 2); // 4 bytes a pixel
    writer.Write(kDepthFormat, 3); // with 8 bits of stencil
    const unsigned viewport[] = {GetFloat24(kPictureWidth / 2.f), GetFloat24(2.f / kPictureWidth),
                                 GetFloat24(kPictureHeight / 2.f), GetFloat24(2.f / kPictureHeight)};
    writer.WriteFollowing(kViewportHalfWidth, viewport, 4);
    writer.Write(kViewportCorner, 0);
    writer.Write(kScissor, 0);
    writer.Write(kClipping, 0);
    writer.Write(kLogicOperation, 3); // takes the new colour
}

// The nearest things get the depth 0 and the farthest 1. On the way there the chip has them from 0 to -1.
void WriteCamera(CommandWriter& writer, const Camera& camera) {
    writer.Write(kDepthScale, GetFloat24(-1));
    writer.Write(kDepthKind, 1);

    const float up = 2 / camera.height;
    const float right = up * kTopHeight / kTopWidth;
    const float depth = camera.farthest / (camera.farthest - camera.nearest);
    // Up on the screen is to the right in the picture, and right on the screen is down.
    const float projection[4][4] = {
        {0, up, 0, 0}, {-right, 0, 0, 0}, {0, 0, depth, depth * camera.nearest}, {0, 0, -1, 0}};
    writer.WriteConstants(kProjection, projection[0], 4);
    writer.WriteConstants(kView, camera.view.rows[0], 3);
    const Matrix back = Invert(camera.view);
    constexpr float kLastRow[4] = {0, 0, 0, 1};
    writer.WriteConstants(kViewBack, back.rows[0], 3);
    writer.WriteConstants(kViewBack + 3, kLastRow, 1);
}

// What the vertex program needs to light vertices. As the game's function at 0x5E95D4 has it, the colours go up to 1,
// and the program works out the products with the material's.
void WriteVertexLights(CommandWriter& writer, const Surroundings& surroundings) {
    float values[3 + 3 * kVertexLightCount][4] = {};
    const auto setColor = [](float (&value)[4], const int (&color)[3]) {
        for (int i = 0; i < 3; i++) {
            value[i] = static_cast<float>(color[i]) / 255;
        }
        value[3] = 1;
    };
    setColor(values[0], surroundings.ambient);
    const std::size_t count = std::min(surroundings.lights.size(), static_cast<std::size_t>(kVertexLightCount));
    for (std::size_t i = 0; i < count; i++) {
        const Light& light = surroundings.lights[i];
        values[kLightsOn - kEvenLight][i] = 1;
        const std::size_t first = kFirstLight - kEvenLight + 3 * i;
        std::ranges::copy(light.direction, values[first]);
        setColor(values[first + 1], light.diffuse);
        setColor(values[first + 2], light.ambient);
    }
    writer.WriteConstants(kEvenLight, values[0], static_cast<int>(std::size(values)));
}

unsigned GetTextureParameters(const Model::TextureUse& use, TextureFormat format) {
    const bool isSmooth = use.smallFilter >= 3;
    const bool isBetweenLevels = use.smallFilter == 2 || use.smallFilter == 5;
    return (format == kEtc1 ? 1u << 5 : 0) | use.largeFilter << 1 | (isSmooth ? 1u << 2 : 0) | use.wrapY << 8 |
           use.wrapX << 12 | (isBetweenLevels ? 1u << 24 : 0);
}

void WriteTextures(CommandWriter& writer, const Model& model, const Model::Material& material, unsigned address) {
    constexpr unsigned kFirst[] = {kTexture0, kTexture1, kTexture2};
    constexpr unsigned kFormats[] = {kTexture0Format, kTexture1Format, kTexture2Format};
    unsigned on = 0;
    for (std::size_t i = 0; i < material.textures.size(); i++) {
        const Model::TextureUse& use = material.textures[i];
        const Assets::Texture& texture = model.textures[use.texture];
        const bool hasLevels = use.smallFilter % 3 != 0;
        const unsigned lastLevel = hasLevels ? static_cast<unsigned>(texture.levels - 1) : 0;
        const float bias = std::clamp(use.levelBias, -16.f, 15.99f) * 256;
        const unsigned values[] = {use.borderColor,
                                   static_cast<unsigned>(texture.width) << 16 | static_cast<unsigned>(texture.height),
                                   GetTextureParameters(use, texture.format),
                                   lastLevel << 16 | (static_cast<unsigned>(static_cast<int>(bias)) & 0x1FFF),
                                   (address + static_cast<unsigned>(texture.offset)) / 8};
        writer.WriteFollowing(kFirst[i], values, 5);
        writer.Write(kFormats[i], texture.format);
        on |= 1u << i;
    }
    writer.Write(kTexturesOn, 0x11000 | on);
}

// Turns around the middle of the texture, then moves and scales, as the game's function at 0x610078 does.
void WriteCoordinates(CommandWriter& writer, const Model::Material& material) {
    constexpr int kFirst[] = {kCoordinates0, kCoordinates1, kCoordinates2};
    float sets[4] = {};
    float kinds[4] = {};
    for (std::size_t i = 0; i < material.coordinates.size(); i++) {
        const Model::Coordinates& coordinates = material.coordinates[i];
        const float sine = std::sin(coordinates.rotation);
        const float cosine = std::cos(coordinates.rotation);
        const float x = 0.5f * (sine - cosine) + 0.5f - coordinates.translation[0];
        const float y = 0.5f * (-sine - cosine) + 0.5f - coordinates.translation[1];
        const float matrix[4][4] = {
            {coordinates.scale[0] * cosine, -coordinates.scale[0] * sine, 0, coordinates.scale[0] * x},
            {coordinates.scale[1] * sine, coordinates.scale[1] * cosine, 0, coordinates.scale[1] * y},
            {0, 0, 1, 0},
            {0, 0, 0, 1}};
        writer.WriteConstants(kFirst[i], matrix[0], i == 0 ? 4 : 3);
        sets[i] = static_cast<float>(coordinates.set);
        kinds[i] = static_cast<float>(coordinates.kind);
    }
    writer.WriteConstants(kSets, sets, 1);
    writer.WriteConstants(kKinds, kinds, 1);
}

// The chip has a table for the depths it counts, which are close together far away. This works back to the distances, as
// the game's function at 0x5ECF30 does.
void WriteFog(CommandWriter& writer, const Camera& camera, const Surroundings& surroundings) {
    const float depth = camera.farthest / (camera.farthest - camera.nearest);
    float left[kFogTableSize + 1];
    for (int i = 0; i <= kFogTableSize; i++) {
        const float distance = depth * camera.nearest / (depth - static_cast<float>(i) / kFogTableSize);
        left[i] = std::clamp((surroundings.fogFarthest - distance) /
                                 (surroundings.fogFarthest - surroundings.fogNearest), 0.f, 1.f);
    }
    const int(&color)[3] = surroundings.fogColor;
    writer.Write(kFogColor, static_cast<unsigned>(color[0] | color[1] << 8 | color[2] << 16));
    writer.WriteFogTable(left);
}

// The product of a light's colour and a material's, as the game's function at 0x5E6EE4 works it out
unsigned PackLight(const int (&light)[3], const float (&material)[4], const float (&more)[4] = {0, 0, 0, 0}) {
    unsigned packed = 0;
    for (int i = 0; i < 3; i++) {
        const auto toByte = [](float part) { return static_cast<int>(part * 255 + 0.5f); };
        const int product = (light[i] * toByte(material[i]) >> 8) + toByte(more[i]);
        packed |= static_cast<unsigned>(std::min(product, 255)) << (20 - 10 * i);
    }
    return packed;
}

// The curves say what the tables have now.
void WriteLighting(CommandWriter& writer, const Model& model, const Model::Material& material,
                   const Surroundings& surroundings, int (&curves)[Model::kLightCurveCount]) {
    const bool isLit = material.hasPixelLighting && !surroundings.lights.empty();
    writer.Write(kPixelLighting, isLit ? 1 : 0);
    writer.Write(kPixelLightingOff, isLit ? 0 : 1);
    if (!isLit) {
        return;
    }
    const Model::Lighting& lighting = material.lighting;
    writer.Write(kAmbientLight, PackLight(surroundings.ambient, material.ambient, lighting.emission));
    writer.Write(kLightCount, static_cast<unsigned>(surroundings.lights.size()) - 1);
    writer.Write(kLighting, lighting.kinds);
    writer.Write(kLightingOff, lighting.off);
    writer.Write(kLightTableSigns, lighting.signs);
    writer.Write(kLightTableInputs, lighting.inputs);
    writer.Write(kLightTableScales, lighting.scales);
    writer.Write(kLightOrder, 0x76543210);
    for (std::size_t i = 0; i < surroundings.lights.size(); i++) {
        const Light& light = surroundings.lights[i];
        constexpr float kWhite[4] = {1, 1, 1, 1};
        const unsigned values[] = {
            PackLight(light.highlights, lighting.highlights[0]),
            PackLight(light.highlights, lighting.reflects ? kWhite : lighting.highlights[1]),
            PackLight(light.diffuse, material.diffuse),
            PackLight(light.ambient, material.ambient),
            GetFloat16(light.direction[0]) | GetFloat16(light.direction[1]) << 16,
            GetFloat16(light.direction[2]),
            0, 0, 0,
            1 | lighting.narrowing}; // it has a direction and no place
        writer.WriteFollowing(kLight0 + 0x10 * static_cast<unsigned>(i), values, static_cast<int>(std::size(values)));
    }
    for (int i = 0; i < Model::kLightCurveCount; i++) {
        const int curve = lighting.curves[i];
        if (curve >= 0 && curve != curves[i]) {
            curves[i] = curve;
            float values[kLightTableSize + 1];
            std::ranges::copy(model.curves[static_cast<std::size_t>(curve)], values);
            writer.WriteLightTable(Model::kLightCurveTables[i], values);
        }
    }
}

void WriteStages(CommandWriter& writer, const Model::Material& material, bool hasFog) {
    for (std::size_t i = 0; i < std::size(kStages); i++) {
        // A stage that is off passes on what the one before it made. The first has none before it.
        unsigned values[] = {i == 0 ? 0 : 0x0FFF0FFFu, 0, 0, 0xFFFFFFFF, 0};
        if (i < material.stages.size()) {
            const Model::Stage& stage = material.stages[i];
            values[0] = stage.sources;
            values[1] = stage.operands;
            values[2] = stage.operations;
            values[3] = material.constants[stage.constant];
            values[4] = stage.scales;
        }
        writer.WriteFollowing(kStages[i], values, 5);
    }
    writer.Write(kStageBuffer, material.keptStages | (hasFog ? 5 : 0));
}

void WriteTests(CommandWriter& writer, const Model::Material& material) {
    const bool isWritten = material.isDepthTested && material.isDepthWritten;
    writer.Write(kCulling, material.culling);
    writer.Write(kDepthOffset, GetFloat24(material.depthOffset));
    writer.Write(kDepthTest, (isWritten ? 1u << 12 : 0) | 0xF00 | material.depthFunction << 4 |
                                 (material.isDepthTested ? 1 : 0));
    writer.Write(kAlphaTest, material.alphaReference << 8 | material.alphaFunction << 4 |
                                 (material.isAlphaTested ? 1 : 0));
    writer.Write(kStencilTest, 0);
    writer.Write(kStencilOperations, 0);
    writer.Write(kColorOperation, 0x00E40000 | (material.isBlended ? 1u << 8 : 0));
    writer.Write(kBlending, material.blending);
    writer.Write(kBlendColor, material.blendColor);
    const unsigned access[] = {material.isBlended ? 0xFu : 0, 0xF, material.isDepthTested ? 2u : 0,
                               isWritten ? 2u : 0};
    writer.WriteFollowing(kColorRead, access, 4);
}

void WriteMaterial(CommandWriter& writer, const Model& model, const Model::Material& material, unsigned address,
                   const Surroundings& surroundings) {
    WriteTextures(writer, model, material, address);
    WriteCoordinates(writer, material);
    WriteStages(writer, material, material.hasFog && surroundings.hasFog);
    WriteTests(writer, material);
    writer.WriteConstants(kDiffuse, material.diffuse, 1);
    writer.WriteConstants(kAmbient, material.ambient, 1);
}

unsigned GetSwitches(const Model::Shape& shape, const Model::Material& material, bool hasLights) {
    unsigned switches = kHasTextures;
    const auto& attributes = shape.attributes;
    switches |= attributes[Model::kTangent].isPresent ? kHasTangents : 0;
    switches |= attributes[Model::kColor].isPresent ? kHasColors : 0;
    for (int i = 0; i < 3; i++) {
        switches |= attributes[Model::kCoordinates0 + i].isPresent ? kHasCoordinates0 << i : 0;
    }
    switches |= material.hasVertexLighting && hasLights ? kHasVertexLighting : 0;
    switches |= material.hasPixelLighting ? kHasPixelLighting : 0;
    return switches;
}

// Each attribute that differs between vertices has an array of its own, and keeps its number.
void WriteShape(CommandWriter& writer, const Model::Shape& shape, unsigned address) {
    const auto& attributes = shape.attributes;
    const float scales[8] = {attributes[Model::kPosition].scale,
                             attributes[Model::kNormal].scale,
                             attributes[Model::kColor].scale,
                             0,
                             attributes[Model::kCoordinates0].scale,
                             attributes[Model::kCoordinates0 + 1].scale,
                             attributes[Model::kCoordinates0 + 2].scale,
                             static_cast<float>(shape.weightCount)};
    writer.WriteConstants(kScales, scales, 2);

    unsigned long long kinds = 0;
    unsigned fixed = 0;
    unsigned arrays[Model::kAttributeCount][3] = {};
    for (int i = 0; i < Model::kAttributeCount; i++) {
        const Model::Attribute& attribute = attributes[i];
        if (!attribute.isPresent || attribute.isConstant) {
            fixed |= 1u << i;
            writer.WriteFixedAttribute(i, attribute.constant);
            continue;
        }
        kinds |= static_cast<unsigned long long>(attribute.type | (attribute.count - 1) << 2) << (4 * i);
        arrays[i][0] = address - kMainMemory + static_cast<unsigned>(attribute.offset);
        arrays[i][1] = static_cast<unsigned>(i);
        arrays[i][2] = 1u << 28 | attribute.count * kTypeSizes[attribute.type] << 16;
    }
    const unsigned base[] = {kMainMemory / 8, static_cast<unsigned>(kinds),
                             static_cast<unsigned>(kinds >> 32) | fixed << 16 | (Model::kAttributeCount - 1u) << 28};
    writer.WriteFollowing(kVertexBase, base, 3);
    writer.WriteFollowing(kVertexArray0, arrays[0], Model::kAttributeCount * 3);
    const unsigned inputs[] = {0x76543210, 8};
    writer.Write(kInputCount, 0xA0000000 | (Model::kAttributeCount - 1u));
    writer.WriteFollowing(kInputMap, inputs, 2);
    writer.Write(kAttributeCount, Model::kAttributeCount - 1u);
}

// As the game's function at 0x156F98 starts a draw
void WriteDraw(CommandWriter& writer, const Model::Part& part, unsigned address) {
    writer.Write(kGeometryStage, 1 << 8);
    writer.Write(kSeparateTriangles, 1 << 8, 2);
    writer.Write(kTriangles, 3 << 8, 2);
    writer.Write(kRestartTriangles, 1);
    writer.Write(kIndices, (address - kMainMemory + static_cast<unsigned>(part.indexOffset)) |
                               (part.hasWideIndices ? 1u << 31 : 0));
    writer.Write(kVertexCount, part.indexCount);
    writer.Write(kFirstVertex, 0);
    writer.Write(kDrawingMode, 0, 1);
    writer.Write(kDrawIndexed, 1);
    writer.Write(kDrawingMode, 1, 1);
}

// As the game's function at 0x5EABB0 sets them
unsigned GetBoneSwitches(const Model::Part& part) {
    if (part.skinning == 2) {
        return kHasSeveralBones | kHasWeights;
    }
    return part.skinning == 1 && part.bones.size() > 1 ? kHasSeveralBones : 0;
}

void WriteBones(CommandWriter& writer, const PlacedModel& placed, const Model::Part& part) {
    const Matrix position = Move(placed.position[0], placed.position[1], placed.position[2]);
    Matrix moves[Model::kLargestBoneCount];
    for (std::size_t i = 0; i < part.bones.size(); i++) {
        moves[i] = position * GetMove(part, *placed.bones, i);
    }
    writer.WriteConstants(kBones, moves[0].rows[0], 3 * static_cast<int>(part.bones.size()));
}

// The meshes of a model from one number up to another
void WriteMeshes(CommandWriter& writer, const PlacedModel& placed, std::size_t first, std::size_t end,
                 const Surroundings& surroundings) {
    const Model& model = *placed.model;
    int curves[Model::kLightCurveCount];
    std::ranges::fill(curves, -1);
    for (std::size_t i = first; i < end; i++) {
        const Model::Material& material = model.materials[model.meshes[i].material];
        const Model::Shape& shape = model.shapes[model.meshes[i].shape];
        WriteMaterial(writer, model, material, placed.address, surroundings);
        WriteLighting(writer, model, material, surroundings, curves);
        WriteShape(writer, shape, placed.address);
        const unsigned switches = GetSwitches(shape, material, !surroundings.lights.empty());
        for (const Model::Part& part : shape.parts) {
            writer.Write(kSwitches, 0x7FFF0000 | switches | GetBoneSwitches(part));
            WriteBones(writer, placed, part);
            WriteDraw(writer, part, placed.address);
        }
    }
}

} // namespace

std::string GetMissing(const Model& model) {
    for (const Model::Mesh& mesh : model.meshes) {
        for (const Model::Coordinates& coordinates : model.materials[mesh.material].coordinates) {
            if (coordinates.kind != 1 && coordinates.kind != 3 && coordinates.kind != 4) {
                return "a kind of texture coordinates";
            }
        }
    }
    return "";
}

// As the game's function at 0x5EB818 joins them, and the one at 0x5EE0CC finds the ways back
Bones GetBones(const Model& model, const Matrix& place) {
    std::vector<Matrix> unscaled; // without the bones' own sizes
    Bones bones;
    for (const Model::Bone& bone : model.bones) {
        const float(&distance)[3] = bone.translation;
        Matrix end = Move(distance[0], distance[1], distance[2]);
        if (bone.parent >= 0 && bone.keepsOwnSize) {
            const float(&size)[3] = model.bones[bone.parent].scale;
            end = unscaled[bone.parent] * Move(distance[0] * size[0], distance[1] * size[1], distance[2] * size[2]);
        } else if (bone.parent >= 0) {
            end = bones.places[bone.parent] * end;
        }
        unscaled.push_back(end * Turn(bone.rotation));
        bones.places.push_back(unscaled.back() * Scale(bone.scale[0], bone.scale[1], bone.scale[2]));
        bones.back.push_back(Invert(bones.places.back()));
    }
    for (Matrix& bone : bones.places) {
        bone = place * bone;
    }
    return bones;
}

// Vertices are given as their bone sees them. Only those that several bones share are where the bones at rest have
// them, so the way back from there comes first. The game's functions at 0x5EDF74 and 0x5EDC64 do this.
Matrix GetMove(const Model::Part& part, const Bones& bones, std::size_t number) {
    const std::size_t bone = static_cast<std::size_t>(part.bones[number]);
    const bool isShared = part.skinning == 2 && part.bones.size() > 1;
    return isShared ? bones.places[bone] * bones.back[bone] : bones.places[bone];
}

bool WriteModels(CommandWriter& writer, std::span<const PlacedModel> models, std::string_view shaders,
                 const Camera& camera, const Surroundings& surroundings, const Backdrop& backdrop) {
    WritePicture(writer);
    if (!writer.LoadVertexProgram(shaders.data(), shaders.size(), 0)) {
        return false;
    }
    if (!backdrop.models.empty()) {
        WriteCamera(writer, {camera.view, camera.height, camera.nearest, backdrop.farthest});
        for (const PlacedModel& placed : backdrop.models) {
            WriteMeshes(writer, placed, 0, placed.model->meshes.size(), {});
        }
    }
    WriteCamera(writer, camera);
    if (surroundings.hasFog) {
        WriteFog(writer, camera, surroundings);
    }
    WriteVertexLights(writer, surroundings);
    const auto write = [&](const PlacedModel& placed, std::size_t first, std::size_t end) {
        if (!placed.surroundings) {
            WriteMeshes(writer, placed, first, end, surroundings);
            return;
        }
        WriteVertexLights(writer, *placed.surroundings);
        WriteMeshes(writer, placed, first, end, *placed.surroundings);
        WriteVertexLights(writer, surroundings);
    };
    for (std::size_t i = models.size(); i-- > 0;) {
        write(models[i], 0, models[i].model->solidCount);
    }
    for (const PlacedModel& placed : models) {
        write(placed, placed.model->solidCount, placed.model->meshes.size());
    }
    return true;
}

} // namespace Models
