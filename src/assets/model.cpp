#include "assets/model.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

#include "assets/bytes.h"

namespace Assets {
namespace {

using namespace std::string_view_literals;

constexpr std::size_t kBoneSize = 0x2C;
constexpr std::size_t kMaterialSize = 0x16C;
constexpr std::size_t kStageSize = 0x28;
constexpr std::size_t kMeshSize = 0x0C;
constexpr std::size_t kAttributeSize = 0x1C;
constexpr std::size_t kKeySize = 0x10;
constexpr std::uint32_t kKeepsResult = 0x8578;
constexpr std::uint32_t kKeepsNothing = 0x8579;

struct Number {
    std::uint32_t inFile;
    unsigned inChip;
};

// The game's tables at 0x6308A0 to 0x630A24
constexpr Number kSources[] = {{0x8577, 0}, {0x6210, 1}, {0x6211, 2},  {0x84C0, 3},  {0x84C1, 4},
                               {0x84C2, 5}, {0x84C3, 6}, {0x8579, 13}, {0x8576, 14}, {0x8578, 15}};
constexpr Number kColorOperands[] = {{0x300, 0},  {0x301, 1},  {0x302, 2},  {0x303, 3},   {0x8580, 4},
                                     {0x8583, 5}, {0x8581, 8}, {0x8584, 9}, {0x8582, 12}, {0x8585, 13}};
constexpr Number kAlphaOperands[] = {{0x302, 0},  {0x303, 1},  {0x8580, 2}, {0x8583, 3},
                                     {0x8581, 4}, {0x8584, 5}, {0x8582, 6}, {0x8585, 7}};
constexpr Number kOperations[] = {{0x1E01, 0}, {0x2100, 1}, {0x104, 2},  {0x8574, 3}, {0x8575, 4},
                                  {0x84E7, 5}, {0x86AE, 6}, {0x86AF, 7}, {0x6401, 8}, {0x6402, 9}};
constexpr Number kScales[] = {{1, 0}, {2, 1}, {4, 2}};
constexpr Number kFilters[] = {{0x2600, 0}, {0x2700, 1}, {0x2702, 2}, {0x2601, 3}, {0x2701, 4}, {0x2703, 5}};
constexpr Number kLargeFilters[] = {{0x2600, 0}, {0x2601, 1}};
constexpr Number kWraps[] = {{0x812F, 0}, {0x812D, 1}, {0x2901, 2}, {0x8370, 3}};
constexpr Number kFunctions[] = {{0x200, 0}, {0x207, 1}, {0x202, 2}, {0x205, 3},
                                 {0x201, 4}, {0x203, 5}, {0x204, 6}, {0x206, 7}};
constexpr Number kEquations[] = {{0x8006, 0}, {0x800A, 1}, {0x800B, 2}, {0x8007, 3}, {0x8008, 4}};
constexpr Number kFactors[] = {{0, 0},      {1, 1},      {0x300, 2},   {0x301, 3},   {0x306, 4},
                               {0x307, 5},  {0x302, 6},  {0x303, 7},   {0x304, 8},   {0x305, 9},
                               {0x8001, 10}, {0x8002, 11}, {0x8003, 12}, {0x8004, 13}, {0x308, 14}};
constexpr Number kBumpTextures[] = {{0x84C0, 0}, {0x84C1, 1}, {0x84C2, 2}, {0x84C3, 3}};
constexpr Number kBumpKinds[] = {{0x62C8, 0}, {0x62C9, 1}, {0x62CA, 2}};
constexpr Number kLightings[] = {{0x62B0, 0}, {0x62B1, 1}, {0x62B2, 2}, {0x62B3, 3},
                                 {0x62B4, 4}, {0x62B5, 5}, {0x62B6, 6}, {0x62B7, 8}};
constexpr Number kFresnels[] = {{0x62C0, 0}, {0x62C1, 1}, {0x62C2, 2}, {0x62C3, 3}};
constexpr Number kLightInputs[] = {{0x62A0, 0}, {0x62A1, 1}, {0x62A2, 2}, {0x62A3, 3}, {0x62A4, 4}, {0x62A5, 5}};
constexpr Number kTypes[] = {{0x1400, 0}, {0x1401, 1}, {0x1402, 2}, {0x1406, 3}};
constexpr unsigned kTypeSizes[] = {1, 1, 2, 4};

class Reader : CheckedBytes {
  public:
    Reader(std::string_view data, Model& model) : CheckedBytes(data), model(model) {}

    void Read() {
        Require(data.starts_with("cmb "sv), "it is not a model");
        // The tangents came with this version. All of the game's models have it.
        Require(Get32(0x08) == 10, "the model has a version that is not known");
        const std::string_view name = Get(0x10, 0x10);
        model.name = name.substr(0, name.find('\0'));
        indices = Get32(0x40);
        ReadBones(GetBlock(0x24, "skl "sv));
        if (const std::string error = ListTextures(data, model.textures); !error.empty()) {
            throw "its textures are damaged";
        }
        ReadCurves(GetBlock(0x38, "luts"sv));
        ReadMaterials(GetBlock(0x2C, "mats"sv));
        const std::size_t meshes = GetBlock(0x34, "sklm"sv);
        ReadShapes(meshes + Get32(meshes + 0x0C));
        ReadMeshes(meshes + Get32(meshes + 0x08));
    }

  private:
    template <int N> void GetFloats(std::size_t offset, float (&values)[N]) const {
        for (int i = 0; i < N; i++) {
            values[i] = GetFloat(offset + 4 * i);
        }
    }

    void GetColor(std::size_t offset, float (&color)[4]) const {
        for (int i = 0; i < 4; i++) {
            color[i] = static_cast<float>(Get8(offset + i)) / 255;
        }
    }

    template <int N> static unsigned GetNumber(const Number (&table)[N], std::uint32_t inFile) {
        const Number* found = std::ranges::find(table, inFile, &Number::inFile);
        Require(found != std::end(table), "a setting is not known");
        return found->inChip;
    }
    template <int N> unsigned GetNumber16(const Number (&table)[N], std::size_t offset) const {
        return GetNumber(table, Get16(offset));
    }

    std::size_t GetBlock(std::size_t field, std::string_view magic) const {
        const std::size_t block = Get32(field);
        Require(Get(block, 4) == magic, "one of its blocks is damaged");
        return block;
    }

    // Says no early to a count that can't be, before memory is taken for it.
    std::uint32_t GetCount(std::size_t offset, std::size_t entries, std::size_t entrySize) const {
        const std::uint32_t count = Get32(offset);
        Require(Contains(data, entries, std::uint64_t{count} * entrySize), "one of its lists is damaged");
        return count;
    }

    void ReadBones(std::size_t block) {
        model.bones.resize(GetCount(block + 8, block + 0x10, kBoneSize));
        for (std::size_t i = 0; i < model.bones.size(); i++) {
            const std::size_t entry = block + 0x10 + i * kBoneSize;
            Model::Bone& bone = model.bones[i];
            bone.parent = GetSigned16(entry + 2);
            bone.keepsOwnSize = (Get16(entry) & 0x1000) != 0;
            Require((Get16(entry) & 0xFFF) == i && bone.parent >= -1 && bone.parent < static_cast<int>(i),
                    "a bone is not where it should be");
            GetFloats(entry + 0x04, bone.scale);
            GetFloats(entry + 0x10, bone.rotation);
            GetFloats(entry + 0x1C, bone.translation);
        }
    }

    // The curves for the tables of the lighting, as the game's function at 0x1DFAC4 follows them
    void ReadCurves(std::size_t block) {
        model.curves.resize(GetCount(block + 8, block + 0x10, 4));
        for (std::size_t i = 0; i < model.curves.size(); i++) {
            const std::size_t curve = block + Get32(block + 0x10 + 4 * i);
            const std::uint32_t count = Get16(curve + 2);
            Require(Get8(curve) == 2 && count != 0, "a curve of its lighting is not known");
            const std::size_t keys = curve + 0x10;
            Get(keys, count * kKeySize);
            for (int place = 0; place < 256; place++) {
                const float value = GetCurveValue(keys, count, static_cast<float>(place));
                model.curves[i][place] = value >= 0 ? std::min(value, 1.f) : 0; // 0 when it is no number
            }
            model.curves[i][256] = model.curves[i][255];
        }
    }

    // A key has its place, the value there, and how steep the curve comes and goes.
    float GetCurveValue(std::size_t keys, std::uint32_t count, float place) const {
        const auto getPlace = [&](std::uint32_t key) {
            return static_cast<float>(static_cast<std::int32_t>(Get32(keys + key * kKeySize)));
        };
        std::uint32_t next = 0;
        while (next < count && getPlace(next) <= place) {
            next++;
        }
        if (next == 0 || next == count) {
            return GetFloat(keys + (next == 0 ? 0 : count - 1) * kKeySize + 4);
        }
        const std::size_t second = keys + next * kKeySize;
        const std::size_t first = second - kKeySize;
        const float start = getPlace(next - 1);
        const float share = (place - start) / (getPlace(next) - start);
        const float value = GetFloat(first + 4);
        return value + (value - GetFloat(second + 4)) * (2 * share - 3) * share * share +
               (place - start) * (share - 1) * ((share - 1) * GetFloat(first + 12) + share * GetFloat(second + 8));
    }

    void ReadMaterials(std::size_t block) {
        const std::size_t entries = block + 0x0C;
        model.materials.resize(GetCount(block + 8, entries, kMaterialSize));
        for (std::size_t i = 0; i < model.materials.size(); i++) {
            ReadMaterial(entries + i * kMaterialSize, entries + model.materials.size() * kMaterialSize,
                         model.materials[i]);
        }
    }

    void ReadMaterial(std::size_t entry, std::size_t stages, Model::Material& material) {
        material.hasPixelLighting = Get8(entry) != 0;
        material.hasVertexLighting = Get8(entry + 1) != 0;
        material.hasFog = Get8(entry + 2) != 0;
        material.depthOffset = Get8(entry + 5) != 0 ? std::ldexp(static_cast<float>(GetSigned16(entry + 6)), -24) : 0;
        // 3 shows both sides. The game has the front sides counterclockwise.
        const unsigned sides = Get8(entry + 4);
        Require(sides <= 3, "a setting is not known");
        material.culling = sides == 3 ? 0 : sides == 1 ? 2 : 1;

        const std::uint32_t textureCount = Get32(entry + 0x08);
        const std::uint32_t coordinateCount = Get32(entry + 0x0C);
        Require(textureCount <= 3 && coordinateCount <= 3, "a material has more textures than there can be");
        for (std::uint32_t i = 0; i < textureCount; i++) {
            const std::size_t use = entry + 0x10 + i * 0x18;
            const int texture = GetSigned16(use);
            Require(texture >= 0 && texture < static_cast<int>(model.textures.size()), "a texture is not there");
            material.textures.push_back({texture, GetNumber16(kFilters, use + 4), GetNumber16(kLargeFilters, use + 6),
                                         GetNumber16(kWraps, use + 8), GetNumber16(kWraps, use + 10),
                                         GetFloat(use + 12), Get32(use + 0x10)});
        }
        for (std::uint32_t i = 0; i < coordinateCount; i++) {
            const std::size_t use = entry + 0x58 + i * 0x18;
            Model::Coordinates coordinates{};
            coordinates.set = static_cast<int>(Get16(use));
            coordinates.kind = static_cast<int>(Get8(use + 2));
            Require(coordinates.set <= 2, "a texture has coordinates that are not there");
            GetFloats(use + 0x04, coordinates.scale);
            GetFloats(use + 0x0C, coordinates.translation);
            coordinates.rotation = GetFloat(use + 0x14);
            material.coordinates.push_back(coordinates);
        }
        ReadLighting(entry, material.lighting);
        GetColor(entry + 0xA4, material.ambient);
        GetColor(entry + 0xA8, material.diffuse);
        for (int i = 0; i < 6; i++) {
            material.constants[i] = Get32(entry + 0xB4 + 4 * i);
        }

        const std::uint32_t stageCount = Get32(entry + 0x120);
        Require(stageCount <= 6, "a material has more colour stages than there can be");
        for (std::uint32_t i = 0; i < stageCount; i++) {
            ReadStage(stages + Get16(entry + 0x124 + 2 * i) * kStageSize, i, material);
        }

        material.isAlphaTested = Get8(entry + 0x130) != 0;
        material.alphaReference = Get8(entry + 0x131);
        material.alphaFunction = GetNumber16(kFunctions, entry + 0x132);
        material.isDepthTested = Get8(entry + 0x134) != 0;
        material.isDepthWritten = Get8(entry + 0x135) != 0;
        material.depthFunction = GetNumber16(kFunctions, entry + 0x136);
        material.isBlended = Get8(entry + 0x138) != 0;
        material.blending = GetNumber(kEquations, Get32(entry + 0x140)) |
                            GetNumber(kEquations, Get32(entry + 0x148)) << 8 |
                            GetNumber16(kFactors, entry + 0x13C) << 16 | GetNumber16(kFactors, entry + 0x13E) << 20 |
                            GetNumber16(kFactors, entry + 0x144) << 24 | GetNumber16(kFactors, entry + 0x146) << 28;
        float blendColor[4];
        GetFloats(entry + 0x14C, blendColor);
        material.blendColor = 0;
        for (int i = 0; i < 4; i++) {
            const float part = blendColor[i] >= 0 ? std::min(blendColor[i], 1.f) : 0; // 0 when it is no number
            material.blendColor |= static_cast<unsigned>(part * 255 + 0.5f) << (8 * i);
        }
    }

    // What the game's functions at 0x136010, 0x60AFB4 and 0x60B224 make of it
    void ReadLighting(std::size_t entry, Model::Lighting& lighting) const {
        const auto isOn = [&](std::size_t offset) { return Get8(entry + offset) != 0; };
        GetColor(entry + 0xA0, lighting.emission);
        GetColor(entry + 0xAC, lighting.highlights[0]);
        GetColor(entry + 0xB0, lighting.highlights[1]);
        const unsigned bumps = GetNumber16(kBumpKinds, entry + 0xDE);
        const unsigned fresnel = GetNumber16(kFresnels, entry + 0xE8);
        lighting.kinds = 0x80000400 | fresnel << 2 | GetNumber16(kLightings, entry + 0xE4) << 4 |
                         GetNumber16(kBumpTextures, entry + 0xDC) << 22 | (isOn(0xEA) ? 1u << 27 : 0) | bumps << 28 |
                         (bumps != 0 && !isOn(0xE0) ? 1u << 30 : 0);
        lighting.off = 0xFF04FFFF | (isOn(0xEB) ? 0 : 1u << 16) | (isOn(0xEC) ? 0 : 1u << 17) |
                       (fresnel == 0 ? 1u << 19 : 0) | (isOn(0xEF) ? 0 : 7u << 20);
        lighting.narrowing = (isOn(0xED) ? 1u << 2 : 0) | (isOn(0xEE) ? 1u << 3 : 0);
        lighting.reflects = isOn(0xEF);
        lighting.signs = lighting.inputs = lighting.scales = 0;
        for (int i = 0; i < Model::kLightCurveCount; i++) {
            constexpr int kShifts[Model::kLightCurveCount] = {0, 4, 24, 20, 16, 12};
            const std::size_t use = entry + 0xF0 + 8 * static_cast<std::size_t>(i);
            lighting.signs |= Get8(use) == 0 ? 2u << kShifts[i] : 0;
            lighting.inputs |= GetNumber16(kLightInputs, use + 2) << kShifts[i];
            lighting.scales |= GetLightScale(GetFloat(use + 4)) << kShifts[i];
            lighting.curves[i] = GetSigned8(use + 1);
            Require(lighting.curves[i] >= -1 && lighting.curves[i] < static_cast<int>(model.curves.size()),
                    "a curve of its lighting is not there");
        }
    }

    static unsigned GetLightScale(float scale) {
        constexpr std::pair<float, unsigned> kLightScales[] = {{1, 0}, {2, 1}, {4, 2}, {8, 3}, {0.25f, 6}, {0.5f, 7}};
        for (const auto& [inFile, inChip] : kLightScales) {
            if (scale == inFile) {
                return inChip;
            }
        }
        throw "a setting is not known";
    }

    void ReadStage(std::size_t entry, std::uint32_t number, Model::Material& material) const {
        Model::Stage stage{};
        stage.operations = GetNumber16(kOperations, entry) | GetNumber16(kOperations, entry + 2) << 16;
        stage.scales = GetNumber16(kScales, entry + 4) | GetNumber16(kScales, entry + 6) << 16;
        // A stage says whether the result in front of it is kept, of the colour and of the alpha. The chip can keep
        // those of the first four.
        for (int i = 0; i < 2; i++) {
            const std::uint32_t kept = Get16(entry + 8 + 2 * i);
            Require(kept == kKeepsResult || kept == kKeepsNothing, "a setting is not known");
            if (kept == kKeepsResult && number >= 1 && number <= 4) {
                material.keptStages |= 1u << (7 + 4 * i + number);
            }
        }
        for (int i = 0; i < 3; i++) {
            stage.sources |= GetNumber16(kSources, entry + 0x0C + 2 * i) << (4 * i) |
                             GetNumber16(kSources, entry + 0x18 + 2 * i) << (16 + 4 * i);
            stage.operands |= GetNumber16(kColorOperands, entry + 0x12 + 2 * i) << (4 * i) |
                              GetNumber16(kAlphaOperands, entry + 0x1E + 2 * i) << (12 + 4 * i);
        }
        const std::uint32_t constant = Get32(entry + 0x24);
        Require(constant < 6, "a colour stage has a constant that is not there");
        stage.constant = static_cast<int>(constant);
        material.stages.push_back(stage);
    }

    void ReadShapes(std::size_t block) {
        Require(Get(block, 4) == "shp "sv, "one of its blocks is damaged");
        model.shapes.resize(GetCount(block + 8, block + 0x10, 2));
        for (std::size_t i = 0; i < model.shapes.size(); i++) {
            ReadShape(block + Get16(block + 0x10 + 2 * i), model.shapes[i]);
        }
    }

    void ReadShape(std::size_t block, Model::Shape& shape) {
        Require(Get(block, 4) == "sepd"sv, "one of its blocks is damaged");
        shape.weightCount = Get16(block + 0x120);
        Require(shape.weightCount <= 4, "a shape has more bones for a vertex than there can be");
        const std::uint32_t partCount = Get16(block + 8);
        unsigned vertexCount = 0;
        for (std::uint32_t i = 0; i < partCount; i++) {
            Model::Part& part = shape.parts.emplace_back();
            ReadPart(block + Get16(block + 0x124 + 2 * i), part);
            vertexCount = std::max(vertexCount, part.vertexCount);
        }

        const std::size_t arrays = GetBlock(0x3C, "vatr"sv);
        const unsigned flags = Get16(block + 0x0A);
        const unsigned counts[] = {3, 3, 3, 4, 2, 2, 2, shape.weightCount, shape.weightCount};
        for (std::size_t i = 0; i < Model::kAttributeCount; i++) {
            const std::size_t entry = block + 0x24 + i * kAttributeSize;
            Model::Attribute& attribute = shape.attributes[i];
            attribute = {};
            attribute.isPresent = (flags >> i & 1) != 0 && counts[i] != 0;
            if (!attribute.isPresent) {
                continue;
            }
            attribute.scale = GetFloat(entry + 4);
            attribute.type = GetNumber16(kTypes, entry + 8);
            attribute.count = counts[i];
            attribute.isConstant = Get16(entry + 10) != 0;
            GetFloats(entry + 12, attribute.constant);
            if (!attribute.isConstant) {
                const std::uint64_t size = Get32(arrays + 0x0C + 8 * i);
                const std::uint64_t offset = Get32(entry);
                const std::uint64_t needed =
                    std::uint64_t{vertexCount} * attribute.count * kTypeSizes[attribute.type];
                attribute.offset = arrays + Get32(arrays + 0x10 + 8 * i) + offset;
                Require(offset <= size && needed <= size - offset && Contains(data, attribute.offset, needed),
                        "a vertex is outside it");
            }
        }
        Require(shape.attributes[Model::kPosition].isPresent, "a shape has no positions");
    }

    void ReadPart(std::size_t block, Model::Part& part) const {
        Require(Get(block, 4) == "prms"sv, "one of its blocks is damaged");
        part.skinning = static_cast<int>(Get16(block + 0x0C));
        Require(part.skinning <= 2, "a setting is not known");
        const std::uint32_t boneCount = Get16(block + 0x0E);
        Require(boneCount <= Model::kLargestBoneCount, "a shape has more bones than there can be");
        const std::size_t bones = block + Get32(block + 0x10);
        for (std::uint32_t i = 0; i < boneCount; i++) {
            const std::uint32_t bone = Get16(bones + 2 * i);
            Require(bone < model.bones.size(), "a bone is not there");
            part.bones.push_back(static_cast<int>(bone));
        }
        Require(!part.bones.empty(), "a shape has no bone");

        const std::size_t triangles = block + Get32(block + 0x14);
        Require(Get(triangles, 4) == "prm "sv, "one of its blocks is damaged");
        const std::uint32_t type = Get16(triangles + 0x10);
        Require(type == 0x1401 || type == 0x1403, "a setting is not known");
        part.hasWideIndices = type == 0x1403;
        part.indexCount = Get16(triangles + 0x14);
        part.indexOffset = indices + std::size_t{Get16(triangles + 0x16)} * 2;
        Get(part.indexOffset, part.indexCount * (part.hasWideIndices ? 2 : 1)); // they are all there
        part.vertexCount = 0;
        for (unsigned i = 0; i < part.indexCount; i++) {
            part.vertexCount = std::max(part.vertexCount, GetVertex(data, part, i) + 1);
        }
    }

    void ReadMeshes(std::size_t block) {
        Require(Get(block, 4) == "mshs"sv, "one of its blocks is damaged");
        const std::uint32_t count = GetCount(block + 8, block + 0x10, kMeshSize);
        model.solidCount = Get16(block + 0x0C);
        Require(model.solidCount <= count, "it has more solid shapes than shapes");
        for (std::uint32_t i = 0; i < count; i++) {
            const std::size_t entry = block + 0x10 + i * kMeshSize;
            const Model::Mesh mesh = {static_cast<int>(Get16(entry)), static_cast<int>(Get8(entry + 2))};
            Require(mesh.shape < static_cast<int>(model.shapes.size()) &&
                        mesh.material < static_cast<int>(model.materials.size()),
                    "a mesh has a shape or a material that is not there");
            model.meshes.push_back(mesh);
        }
    }

    Model& model;
    std::size_t indices = 0;
};

} // namespace

std::string ReadModel(std::string_view data, Model& model) {
    model = {};
    try {
        Reader(data, model).Read();
    } catch (const char* error) {
        model = {};
        return error;
    }
    return "";
}

unsigned GetVertex(std::string_view data, const Model::Part& part, unsigned index) {
    const CheckedBytes bytes(data);
    return part.hasWideIndices ? bytes.Get16(part.indexOffset + std::size_t{index} * 2)
                               : bytes.Get8(part.indexOffset + index);
}

float GetNumber(std::string_view data, const Model::Attribute& attribute, unsigned vertex, unsigned number) {
    if (attribute.isConstant || !attribute.isPresent) {
        return attribute.constant[number] * attribute.scale;
    }
    const std::size_t place = std::size_t{vertex} * attribute.count + number;
    const std::size_t offset = attribute.offset + place * kTypeSizes[attribute.type];
    const CheckedBytes bytes(data);
    switch (attribute.type) {
    case 0:
        return static_cast<float>(bytes.GetSigned8(offset)) * attribute.scale;
    case 1:
        return static_cast<float>(bytes.Get8(offset)) * attribute.scale;
    case 2:
        return static_cast<float>(bytes.GetSigned16(offset)) * attribute.scale;
    default:
        return bytes.GetFloat(offset) * attribute.scale;
    }
}

} // namespace Assets
