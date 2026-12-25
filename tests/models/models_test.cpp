// Reads models made here, checks the commands written for them, and draws them. Only drawing needs a graphics card.
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <tuple>

#include <SDL3/SDL.h>

#include "../assets/animation_builder.h"
#include "assets/archive.h"
#include "assets/bytes.h"
#include "assets/compression.h"
#include "assets/model.h"
#include "assets/version.h"
#include "device.h"
#include "imamura/image.h"
#include "imamura/video.h"
#include "model_builder.h"
#include "models/animation.h"
#include "models/commands.h"
#include "models/matrix.h"
#include "models/viewer.h"

using namespace Imamura;
using namespace std::string_view_literals;
using Assets::Model;
namespace fs = std::filesystem;

// A model with a bit of everything that is read
static ModelBuilder MakeFull() {
    ModelBuilder builder;
    builder.bones = {{}, {0, 2, 1, 2, 3}, {1, 0.5f, 4, 0, 0, {0.5f, 1, 2}, true}};
    builder.textures = {{"first", 0x6757, 0x1401, 8, 8, 1, std::string(64, '\x40')},
                        {"second", 0x6752, 0x1401, 16, 8, 1, std::string(512, '\x70')}};
    MadeMaterial plain;
    plain.diffuse = 0x40302010;
    MadeMaterial full;
    full.textures = {{1, 1, {2, 3}, {0.5f, 0.25f}, 1, 0x2601}, {0, 3}};
    full.stages = {{0x2100, {0x84C0, 0x84C1, 0x8576}, 0x104, {0x8576, 0x84C0, 0x8577}, 0x8579, 2},
                   {0x1E01, {0x8578, 0x8577, 0x8577}, 0x1E01, {0x8577, 0x8577, 0x8577}, 0x8578},
                   {0x1E01, {0x8579, 0x8577, 0x8577}, 0x1E01, {0x8577, 0x8577, 0x8577}, 0x8579, 0, 0x8578}};
    full.depthOffset = -256;
    full.constants[2] = 0x04030201;
    full.sides = 3;
    full.isBlended = true;
    full.isDepthWritten = true;
    full.lighting = {.isOn = true, .emission = 0x00000005, .highlights = {0xFF0000FF, 0xFF00FF00},
                     .bumpTexture = 0x84C1, .bumpKind = 0x62C9, .kind = 0x62B7, .fresnel = 0x62C3,
                     .switches = {true, true, false, false, true, false}};
    full.lighting.tables[0] = {1, 0x62A3, 0.5f};
    full.lighting.tables[4] = {0, 0x62A1, 8, false};
    // A straight line and a curve that starts and ends level
    builder.curves = {{{0, 0, 0, 1 / 256.f}, {256, 1, 1 / 256.f, 0}}, {{64, 0.25f, 0, 0}, {128, 0.75f, 0, 0}}};
    builder.materials = {plain, full};
    MadeShape colored = MakeRectangle(-1, -1, 1, 1, 0, 2);
    colored.hasColors = true;
    colored.hasWideIndices = true;
    MadeShape shared = MakeRectangle(-2, -2, 2, 2);
    shared.bones = {2, 0, 1};
    shared.skinning = 2;
    shared.vertices[1].bones[0] = 1;
    shared.vertices[1].bones[1] = 2;
    shared.vertices[1].weights[0] = 70;
    shared.vertices[1].weights[1] = 30;
    builder.shapes = {shared, colored};
    builder.meshes = {{1, 1}, {0, 0}};
    builder.solidCount = 1;
    return builder;
}

static void Reads() {
    const std::string data = MakeFull().Build();
    Model model;
    CHECK(Assets::ReadModel(data, model) == "");
    CHECK(model.name == "title_logo" && model.bones.size() == 3 && model.textures.size() == 2);
    CHECK(model.bones[2].parent == 1 && model.bones[1].scale[1] == 2 && model.bones[1].translation[2] == 3);
    CHECK(model.bones[2].rotation[0] == 0.5f && model.bones[2].rotation[2] == 2);
    CHECK(model.bones[2].keepsOwnSize && !model.bones[1].keepsOwnSize && model.solidCount == 1);

    CHECK(model.materials.size() == 2);
    const Model::Material& material = model.materials[1];
    CHECK(material.culling == 0 && model.materials[0].culling == 2);
    CHECK(material.textures.size() == 2 && material.textures[0].texture == 1 && material.textures[0].smallFilter == 3);
    CHECK(material.textures[0].largeFilter == 1 && material.textures[0].wrapX == 2);
    CHECK(material.coordinates[0].kind == 1 && material.coordinates[1].kind == 3);
    CHECK(material.coordinates[0].scale[1] == 3 && material.coordinates[0].translation[0] == 0.5f);
    CHECK(material.coordinates[0].rotation == 1);
    CHECK(material.stages.size() == 3 && material.stages[0].operations == (1 | 2 << 16));
    CHECK(material.stages[0].sources == (3 | 4 << 4 | 14 << 8 | 14 << 16 | 3 << 20 | 0 << 24));
    // The colour in front of the second stage, and the alpha in front of the third
    CHECK(material.keptStages == (1 << 8 | 1 << 13) && material.stages[2].sources == 13);
    CHECK(material.depthOffset == -256 / 16777216.f && model.materials[0].depthOffset == 0);
    std::string without = data; // the number stays, but does not count
    without[Assets::Read32(data, 0x2C) + 12 + 0x16C + 5] = 0;
    Model other;
    CHECK(Assets::ReadModel(without, other) == "" && other.materials[1].depthOffset == 0);
    CHECK(material.stages[0].constant == 2 && material.constants[2] == 0x04030201);
    CHECK(material.isBlended && material.blending == (6u << 16 | 7u << 20 | 1u << 24));
    CHECK(material.isDepthTested && material.isDepthWritten && material.depthFunction == 4);
    CHECK(std::abs(model.materials[0].diffuse[1] - 32 / 255.f) < 1e-6f);

    const Model::Lighting& lighting = material.lighting;
    CHECK(material.hasPixelLighting && !model.materials[0].hasPixelLighting);
    CHECK(lighting.emission[0] == 5 / 255.f && lighting.highlights[0][0] == 1 && lighting.highlights[0][1] == 0);
    CHECK(lighting.highlights[1][1] == 1);
    CHECK(lighting.kinds == (0x80000400 | 3 << 2 | 8 << 4 | 1 << 22 | 1 << 27 | 1 << 28));
    CHECK(lighting.off == (0xFF04FFFF | 1 << 17 | 7 << 20) && lighting.narrowing == 1 << 3 && !lighting.reflects);
    CHECK(lighting.signs == 1 << 17 && lighting.inputs == (3 | 1 << 16) && lighting.scales == (7 | 3 << 16));
    CHECK(lighting.curves[0] == 1 && lighting.curves[1] == -1 && lighting.curves[4] == 0);
    const Model::Lighting& none = model.materials[0].lighting;
    CHECK(none.kinds == 0x80000400 && none.off == (0xFF04FFFF | 3 << 16 | 1 << 19 | 7 << 20) && none.signs == 0);
    CHECK(model.curves.size() == 2);
    const auto& [line, curve] = std::tie(model.curves[0], model.curves[1]);
    for (int i = 0; i < 256; i++) {
        CHECK(std::abs(line[i] - static_cast<float>(i) / 256) < 1e-5f);
    }
    CHECK(line[256] == line[255] && curve[0] == 0.25f && curve[64] == 0.25f && curve[128] == 0.75f);
    CHECK(curve[96] == 0.5f && curve[80] == 0.328125f && curve[255] == 0.75f);

    CHECK(model.shapes.size() == 2 && model.meshes.size() == 2 && model.meshes[0].shape == 1);
    const Model::Shape& shape = model.shapes[1];
    CHECK(shape.parts.size() == 1 && shape.parts[0].bones == std::vector{2} && shape.parts[0].vertexCount == 4);
    CHECK(shape.parts[0].hasWideIndices && !model.shapes[0].parts[0].hasWideIndices);
    CHECK(shape.attributes[Model::kColor].isPresent && !model.shapes[0].attributes[Model::kColor].isPresent);
    CHECK(shape.attributes[Model::kNormal].isConstant && shape.attributes[Model::kNormal].constant[2] == 1);
    CHECK(shape.attributes[Model::kCoordinates0].type == 2 && shape.attributes[Model::kCoordinates0].count == 2);

    // The other one moves with several bones.
    const Model::Shape& shared = model.shapes[0];
    CHECK(shared.weightCount == 2 && shared.parts[0].skinning == 2 && shared.parts[0].bones == (std::vector{2, 0, 1}));
    const auto get = [&](const Model::Shape& of, int attribute, unsigned vertex, unsigned number) {
        return Assets::GetNumber(data, of.attributes[attribute], vertex, number);
    };
    CHECK(get(shared, Model::kBones, 1, 0) == 1 && get(shared, Model::kBones, 1, 1) == 2);
    CHECK(std::abs(get(shared, Model::kWeights, 1, 1) - 0.3f) < 1e-6f && get(shared, Model::kBones, 2, 0) == 0);
    CHECK(get(shared, Model::kPosition, 2, 1) == 2 && get(shared, Model::kPosition, 1, 1) == -2);
    CHECK(get(shape, Model::kCoordinates0, 2, 0) == 1 && get(shape, Model::kNormal, 3, 2) == 1);

    // The numbers of a vertex in each type there is, and for all vertices
    const auto getFrom = [](int type, std::string_view bytes) {
        Model::Attribute attribute{};
        attribute.isPresent = true;
        attribute.type = type;
        attribute.count = 2;
        attribute.offset = 1;
        attribute.scale = 0.5f;
        return Assets::GetNumber(bytes, attribute, 1, 1);
    };
    CHECK(getFrom(0, "____\xFE"sv) == -1 && getFrom(1, "____\xFE"sv) == 127);
    CHECK(getFrom(2, "_______\xFE\xFF"sv) == -1 && getFrom(3, "_____________\0\0\x40\x40"sv) == 1.5f);
    CHECK(Assets::GetNumber("cmb", {}, 1, 1) == 0);
    Model::Attribute same{};
    same.isPresent = same.isConstant = true;
    same.constant[1] = 3;
    same.scale = 0.5f;
    CHECK(Assets::GetNumber("", same, 1, 1) == 1.5f);
}

// Whatever is wrong with a file, reading it ends, and what it gives can be used.
static Models::Surroundings MakeSurroundings() {
    Models::Surroundings surroundings{};
    surroundings.lights = {{{0, 0, 1}, {10, 20, 30}, {100, 200, 255}, {255, 255, 255}},
                           {{-0.5f, 0.25f, 2}, {0, 0, 0}, {0, 0, 0}, {64, 128, 32}}};
    std::ranges::fill(surroundings.ambient, 128);
    surroundings.hasFog = true;
    surroundings.fogColor[0] = 1;
    surroundings.fogColor[2] = 3;
    surroundings.fogNearest = 1;
    surroundings.fogFarthest = 2;
    return surroundings;
}

static void Damaged() {
    const std::string data = MakeFull().Build();
    Model model;
    for (std::size_t size = 0; size < data.size(); size += 7) {
        CHECK(Assets::ReadModel(std::string_view(data).substr(0, size), model) != "");
        CHECK(model.meshes.empty() && model.bones.empty());
    }
    std::vector<unsigned char> list(0x40000);
    const std::string shaders = BuildModelShader();
    int refused = 0;
    for (std::size_t offset = 0; offset < data.size(); offset++) {
        for (const int value : {0x00, 0x7F, 0xFF}) {
            std::string changed = data;
            changed[offset] = static_cast<char>(value);
            if (!Assets::ReadModel(changed, model).empty()) {
                refused++;
                continue;
            }
            Models::GetMissing(model);
            CommandWriter writer(kMainMemory, 0x40000);
            const Models::Bones bones = Models::GetBones(model);
            const Models::PlacedModel placed{&model, &bones, kMainMemory + 0x100000, {}};
            CHECK(Models::WriteModels(writer, {&placed, 1}, shaders, {{}, 1, 1, 2}, MakeSurroundings()));
        }
    }
    CHECK(refused > 100);

    const auto check = [&](std::size_t offset, unsigned value, const char* error) {
        std::string changed = data;
        changed[offset] = static_cast<char>(value);
        CHECK(Assets::ReadModel(changed, model) == error);
    };
    check(0, 'x', "it is not a model");
    check(8, 6, "the model has a version that is not known");
    const std::size_t bones = Assets::Read32(data, 0x24);
    check(bones + 0x10 + 0x2C + 2, 1, "a bone is not where it should be");
    const std::size_t materials = Assets::Read32(data, 0x2C);
    check(materials + 12 + 0x16C + 0x10, 2, "a texture is not there");
    check(materials + 12 + 0x16C + 0xF1, 2, "a curve of its lighting is not there");
    check(Assets::Read32(data, 0x38) + 0x18 + 2, 0, "a curve of its lighting is not known");
    check(Assets::Read32(data, 0x34) + 0x1C, 3, "it has more solid shapes than shapes");
    const std::size_t stages = materials + 12 + 2 * 0x16C;
    check(stages + 0x28 + 8, 0x77, "a setting is not known"); // what the second one keeps
    const std::size_t part = data.find("prms");
    check(part + 0x0C, 3, "a setting is not known");
    check(part + 0x0E, 11, "a shape has more bones than there can be");
    check(part + 0x18 + 2, 3, "a bone is not there");
}

static float FromFloat24(unsigned bits) {
    return bits << 1 >> 1 == 0 ? 0.f
                               : std::ldexp(1 + static_cast<float>(bits & 0xFFFF) / 65536,
                                            static_cast<int>(bits >> 16 & 0x7F) - 63) * (bits >> 23 & 1 ? -1.f : 1.f);
}

// What a list does
struct Commands {
    std::map<unsigned, unsigned> registers; // as they were last set
    std::map<unsigned, std::array<float, 4>> constants;
    std::vector<unsigned> draws; // where the indices of each are in the main memory
    std::vector<std::array<float, 3>> places; // where the bone of each is
    std::vector<unsigned> switches; // of the vertex program, for each
    std::vector<std::vector<Models::Matrix>> bones; // the ten there is space for, for each

    explicit Commands(CommandWriter& writer) {
        const unsigned size = writer.Finish();
        CHECK(size != 0);
        const unsigned* words = static_cast<unsigned*>(GetGraphicsMemory(kMainMemory, size));
        for (unsigned i = 0; i + 1 < size / 4;) {
            const unsigned header = words[i + 1];
            const unsigned more = header >> 20 & 0x7FF;
            unsigned mask = 0;
            for (int byte = 0; byte < 4; byte++) {
                mask |= header >> (16 + byte) & 1 ? 0xFFu << (8 * byte) : 0;
            }
            for (unsigned j = 0; j <= more; j++) {
                Write((header & 0xFFFF) + (header >> 31 ? j : 0), words[j == 0 ? i : i + 1 + j], mask);
            }
            i += (2 + more + 1) / 2 * 2;
        }
    }

private:
    void Write(unsigned number, unsigned word, unsigned mask) {
        unsigned& value = registers[number];
        value = (value & ~mask) | (word & mask);
        if (number == kConstantIndex) {
            next = word;
            waiting.clear();
        } else if (number == kConstantIndex + 1) {
            waiting.push_back(word);
            if (waiting.size() == 3) { // the last number is in the highest bits of the first word
                constants[next++] = {FromFloat24(waiting[2] & 0xFFFFFF),
                                     FromFloat24(waiting[2] >> 24 | (waiting[1] & 0xFFFF) << 8),
                                     FromFloat24(waiting[1] >> 16 | (waiting[0] & 0xFF) << 16),
                                     FromFloat24(waiting[0] >> 8)};
                waiting.clear();
            }
        } else if (number == kDrawIndexed) {
            draws.push_back(registers[kIndices] & 0x7FFFFFFF);
            places.push_back({constants[20][3], constants[21][3], constants[22][3]});
            switches.push_back(registers[kSwitches] & 0xFFFF);
            std::vector<Models::Matrix>& own = bones.emplace_back(10);
            for (unsigned i = 0; i < 30; i++) {
                std::ranges::copy(constants[20 + i], own[i / 3].rows[i % 3]);
            }
        }
    }

    unsigned next = 0;
    std::vector<unsigned> waiting;
};

// The registers for a material and a shape have what the game's functions would put there.
static void Writes() {
    ModelBuilder builder = MakeFull();
    builder.materials[1].hasFog = builder.materials[1].hasVertexLighting = true;
    builder.meshes = {{1, 1}};
    const std::string data = builder.Build();
    Model model;
    CHECK(Assets::ReadModel(data, model) == "" && Models::GetMissing(model) == "");
    const unsigned address = kMainMemory + 0x100000;
    const std::string shaders = BuildModelShader();
    const Models::Bones bones = Models::GetBones(model);
    const Models::PlacedModel placed{&model, &bones, address, {}};
    // The camera is 5 to the right of the middle and looks along x.
    const Models::Camera camera = {Models::TurnRight(3.14159265f / 2) * Models::Move(-5, 0, 0), 1, 1, 2};
    const auto write = [&](const Models::Surroundings& surroundings) {
        CommandWriter writer(kMainMemory, 0x40000);
        CHECK(Models::WriteModels(writer, {&placed, 1}, shaders, camera, surroundings));
        return Commands(writer);
    };
    Commands commands = write({});
    auto& registers = commands.registers;
    CHECK(registers[kDepthOffset] == GetFloat24(-256 / 16777216.f) && registers[kDepthScale] == GetFloat24(-1));
    CHECK(registers[kCulling] == 0 && registers[kDepthTest] == (1 | 4 << 4 | 0xF00 | 1 << 12));
    CHECK(registers[kColorOperation] == 0x00E40100 && registers[kBlending] == 0x01760000);
    CHECK(registers[kColorRead] == 0xF && registers[kDepthRead] == 2 && registers[kDepthWrite] == 2);
    CHECK(registers[kTexturesOn] == 0x11003 && registers[kTexture0 + 1] == (16 << 16 | 8));
    CHECK(registers[kTexture0 + 2] == (1 << 1 | 1 << 2 | 2 << 8 | 2 << 12) && registers[kTexture0Format] == 0);
    CHECK(registers[kTexture0 + 4] == (address + model.textures[1].offset) / 8);
    CHECK(registers[kTexture1 + 4] == (address + model.textures[0].offset) / 8 && registers[kTexture1Format] == 7);
    CHECK(registers[kStage0] == model.materials[1].stages[0].sources && registers[kStage0 + 3] == 0x04030201);
    CHECK(registers[kStage3] == 0x0FFF0FFF && registers[kStage5 + 3] == 0xFFFFFFFF);
    // The switches: textures, colours, the first coordinates and the lighting of each pixel, and with lights that of
    // the vertices
    constexpr unsigned kExpectedSwitches = 1 << 1 | 1 << 5 | 1 << 6 | 1 << 10;
    CHECK((registers[kSwitches] & 0xFFFF) == kExpectedSwitches);
    CHECK(registers[kVertexBase + 1] == (0xB | 0xD << 12 | 0x6 << 16));
    CHECK(registers[kVertexBase + 2] == (0x1E6u << 16 | 8u << 28));
    CHECK(registers[kIndices] == ((0x100000 + model.shapes[1].parts[0].indexOffset) | 1u << 31));
    CHECK(registers[kVertexCount] == 6 && registers[kGeometryStage] == 0x100);

    // Without lights and fog around it, a model has none.
    CHECK(registers[kPixelLighting] == 0 && registers[kPixelLightingOff] == 1);
    CHECK(registers[kStageBuffer] == (1 << 8 | 1 << 13));
    CHECK((commands.constants[75] == std::array<float, 4>{}));
    commands = write(MakeSurroundings());
    CHECK((registers[kSwitches] & 0xFFFF) == (kExpectedSwitches | 1 << 9));
    CHECK(registers[kPixelLighting] == 1 && registers[kPixelLightingOff] == 0);
    CHECK(registers[kStageBuffer] == (5 | 1 << 8 | 1 << 13) && registers[kFogColor] == (1 | 3 << 16));
    const Model::Lighting& lighting = model.materials[1].lighting;
    CHECK(registers[kLighting] == lighting.kinds && registers[kLightingOff] == lighting.off);
    CHECK(registers[kLightTableSigns] == lighting.signs && registers[kLightTableInputs] == lighting.inputs);
    CHECK(registers[kLightTableScales] == lighting.scales);
    CHECK(registers[kLightCount] == 1 && (registers[kLightOrder] & 0xFF) == 0x10);
    // Half of the white of the material, less what is lost to whole numbers, and the red it has of its own
    CHECK(registers[kAmbientLight] == (132 << 20 | 127 << 10 | 127));
    CHECK(registers[kLight0] == 254 << 20 && registers[kLight0 + 1] == 254 << 10);
    CHECK(registers[kLight0 + 2] == (99 << 20 | 199 << 10 | 254));
    CHECK(registers[kLight0 + 3] == (9 << 20 | 19 << 10 | 29));
    CHECK(registers[kLight0 + 4] == 0 && registers[kLight0 + 5] == GetFloat16(1) && registers[kLight0 + 9] == 0b1001);
    CHECK(registers[kLight0 + 0x10] == 63 << 20 && registers[kLight0 + 0x11] == 127 << 10);
    CHECK(registers[kLight0 + 0x14] == (GetFloat16(-0.5f) | GetFloat16(0.25f) << 16));
    CHECK(registers[kLightTableIndex] == 4 << 8 && registers[kLightTable] == (0xFF0 | 0 << 12)); // the last one written

    // From what the camera sees back to the scene: what is in front of it is along x.
    auto& constants = commands.constants;
    const auto isNear = [&](unsigned number, std::array<float, 4> expected) {
        return std::ranges::equal(constants[number], expected,
                                  [](float a, float b) { return std::abs(a - b) < 1e-4f; });
    };
    CHECK(isNear(70, {0, 0, -1, 5}) && isNear(71, {0, 1, 0, 0}) && isNear(72, {1, 0, 0, 0}));
    CHECK(isNear(73, {0, 0, 0, 1}));
    // The light at vertices: from everywhere, which lights there are, and for each where it is, its colour and its even
    // part
    CHECK(isNear(74, {128 / 255.f, 128 / 255.f, 128 / 255.f, 1}) && isNear(75, {1, 1, 0, 0}) && isNear(76, {}));
    CHECK(isNear(77, {0, 0, 1, 0}) && isNear(78, {100 / 255.f, 200 / 255.f, 1, 1}));
    CHECK(isNear(79, {10 / 255.f, 20 / 255.f, 30 / 255.f, 1}) && isNear(80, {-0.5f, 0.25f, 2, 0}));
    CHECK(isNear(81, {0, 0, 0, 1}) && isNear(82, {0, 0, 0, 1}) && isNear(83, {}) && isNear(88, {}));

    // Without enough room there is no list, and without a program nothing is written.
    CommandWriter small(kMainMemory, 0x100);
    CHECK(Models::WriteModels(small, {&placed, 1}, shaders, camera, {}) && small.Finish() == 0);
    CommandWriter other(kMainMemory, 0x40000);
    CHECK(!Models::WriteModels(other, {&placed, 1}, "no program", camera, {}));
}

// The solid shapes of the last model come first, and what is left of it last.
static void Several() {
    ModelBuilder builder;
    builder.materials = {{}};
    builder.shapes = {MakeRectangle(0, 0, 1, 1), MakeRectangle(1, 0, 2, 1), MakeRectangle(2, 0, 3, 1)};
    builder.meshes = {{0, 0}, {1, 0}, {2, 0}};
    builder.solidCount = 2;
    Model first, second;
    CHECK(Assets::ReadModel(builder.Build(), first) == "");
    builder.solidCount = 1;
    CHECK(Assets::ReadModel(builder.Build(), second) == "");
    const Models::Bones bones = Models::GetBones(first);
    const Models::PlacedModel placed[] = {{&first, &bones, kMainMemory + 0x100000, {7, 1, 2}},
                                          {&second, &bones, kMainMemory + 0x200000, {-9, -4, 5}}};
    CommandWriter writer(kMainMemory, 0x40000);
    CHECK(Models::WriteModels(writer, placed, BuildModelShader(), {{}, 1, 1, 2}, {}));
    const Commands commands(writer);
    std::vector<unsigned> expected;
    std::vector<std::array<float, 3>> places;
    for (const auto& [model, shape] : {std::pair{1, 0}, {0, 0}, {0, 1}, {0, 2}, {1, 1}, {1, 2}}) {
        const Model& own = *placed[model].model;
        expected.push_back(placed[model].address - kMainMemory +
                           static_cast<unsigned>(own.shapes[shape].parts[0].indexOffset));
        places.push_back(std::to_array(placed[model].position));
    }
    CHECK(commands.draws == expected && commands.places == places);
}

// Turning around the three axes one after the other gives the same as the matrix for all of them.
static void Angles() {
    constexpr float kAngles[3] = {0.3f, -0.8f, 1.9f};
    Model model;
    model.bones = {{-1, false, {1, 1, 1}, {kAngles[0], kAngles[1], kAngles[2]}, {4, 5, 6}}};
    const Models::Matrix bone = Models::GetBones(model).places[0];
    for (int i = 0; i < 3; i++) {
        float point[3] = {};
        point[i] = 1;
        for (int axis = 0; axis < 3; axis++) {
            float& first = point[(axis + 1) % 3];
            float& second = point[(axis + 2) % 3];
            const float turned = std::cos(kAngles[axis]) * first - std::sin(kAngles[axis]) * second;
            second = std::sin(kAngles[axis]) * first + std::cos(kAngles[axis]) * second;
            first = turned;
        }
        for (int row = 0; row < 3; row++) {
            CHECK(std::abs(bone.rows[row][i] - point[row]) < 1e-6f);
            CHECK(bone.rows[row][3] == model.bones[0].translation[row]);
        }
    }
}

static bool IsNear(const Models::Matrix& matrix, const Models::Matrix& expected) {
    return std::ranges::equal(std::span(matrix.rows[0], 12), std::span(expected.rows[0], 12),
                              [](float a, float b) { return std::abs(a - b) < 1e-3f; });
}

// The way back leads to where a matrix came from, whatever it does.
static void WaysBack() {
    const Models::Matrix there = Models::Move(4, -5, 6) * Models::Turn({0.3f, -0.8f, 1.9f}) * Models::Scale(2, 0.5f, -3);
    CHECK(IsNear(Models::Invert(there) * there, {}) && IsNear(there * Models::Invert(there), {}));
    CHECK(!IsNear(there, {}) && IsNear(Models::Invert(Models::Move(1, 2, 3)), Models::Move(-1, -2, -3)));
    CHECK(IsNear(Models::Invert(Models::Move(1, 2, 3) * Models::Scale(1, 0, 1)), {})); // there is none
}

// What was below is on the side it was turned to, and what is at right angles to the way there stays where it is.
static void TurnsDown() {
    CHECK(IsNear(Models::TurnDownTo({0, -2, 0}), {}));
    CHECK(IsNear(Models::TurnDownTo({3, 0, 0}), {{{0, -1, 0, 0}, {1, 0, 0, 0}, {0, 0, 1, 0}}}));
    CHECK(IsNear(Models::TurnDownTo({0, 0, 4}), {{{1, 0, 0, 0}, {0, 0, 1, 0}, {0, -1, 0, 0}}}));
    const Models::Matrix turned = Models::TurnDownTo({-2, 3, 6});
    const float direction[] = {-2, 3, 6}; // 7 long
    const float side[] = {6, 0, 2};
    Models::Matrix back;
    for (int i = 0; i < 3; i++) {
        CHECK(std::abs(-7 * turned.rows[i][1] - direction[i]) < 1e-5f);
        CHECK(std::abs(6 * turned.rows[i][0] + 2 * turned.rows[i][2] - side[i]) < 1e-5f);
        for (int j = 0; j < 3; j++) {
            back.rows[i][j] = turned.rows[j][i];
        }
    }
    CHECK(IsNear(Models::Invert(turned), back)); // it keeps the size and the shape
}

// Vertices of a shape with weights are where the bones at rest have them, and the others as their bone sees them.
static void Moves() {
    ModelBuilder builder;
    builder.bones = {{-1, 2, 1, 2, 3, {0.3f, -0.8f, 1.9f}}, {-1, 1, 4, 0, 0}, {1, 1, 0, 5, 0}};
    builder.materials = {{}};
    const std::tuple<std::vector<int>, int, unsigned> kinds[] = {
        // the bones, how they are used, and the vertex program's switches for that
        {{1}, 0, 0}, {{2}, 1, 0}, {{2, 1}, 1, 1 << 2}, {{1}, 2, 1 << 2 | 1 << 3}, {{0, 2, 1}, 2, 1 << 2 | 1 << 3}};
    for (const auto& [bones, skinning, switches] : kinds) {
        builder.meshes.push_back({static_cast<int>(builder.shapes.size()), 0});
        MadeShape& shape = builder.shapes.emplace_back(MakeRectangle(0, 0, 1, 1));
        shape.bones = bones;
        shape.skinning = skinning;
    }
    Model model;
    CHECK(Assets::ReadModel(builder.Build(), model) == "");
    Models::Bones bones = Models::GetBones(model);
    const auto write = [&] {
        const Models::PlacedModel placed{&model, &bones, kMainMemory + 0x100000, {0, 0, 10}};
        CommandWriter writer(kMainMemory, 0x40000);
        CHECK(Models::WriteModels(writer, {&placed, 1}, BuildModelShader(), {{}, 1, 1, 2}, {}));
        return Commands(writer);
    };
    const Commands atRest = write();
    CHECK(atRest.draws.size() == std::size(kinds));
    for (std::size_t i = 0; i < std::size(kinds); i++) {
        CHECK((atRest.switches[i] & 0b1100) == std::get<2>(kinds[i]));
    }
    CHECK(IsNear(atRest.bones[0][0], Models::Move(4, 0, 10)) && IsNear(atRest.bones[1][0], Models::Move(4, 5, 10)));
    CHECK(IsNear(atRest.bones[2][0], Models::Move(4, 5, 10)) && IsNear(atRest.bones[2][1], Models::Move(4, 0, 10)));
    CHECK(IsNear(atRest.bones[3][0], Models::Move(4, 0, 10)));
    for (int i = 0; i < 3; i++) {
        CHECK(IsNear(atRest.bones[4][i], Models::Move(0, 0, 10)));
    }

    // A quarter turn of the second bone where it is takes what is 2 to the right of it to 2 above it.
    const float quarter[3] = {0, 0, 3.14159265f / 2};
    bones.places[1] = bones.places[1] * Models::Turn(quarter);
    const Commands turned = write();
    const auto isAt = [](const Models::Matrix& matrix, float x, float expectedX, float expectedY) {
        const Models::Matrix point = matrix * Models::Move(x, 0, 0);
        return std::abs(point.rows[0][3] - expectedX) < 1e-3f && std::abs(point.rows[1][3] - expectedY) < 1e-3f &&
               std::abs(point.rows[2][3] - 10) < 1e-3f;
    };
    CHECK(isAt(turned.bones[0][0], 2, 4, 2) && isAt(turned.bones[2][1], 2, 4, 2) && isAt(turned.bones[3][0], 2, 4, 2));
    CHECK(isAt(turned.bones[4][2], 6, 4, 2) && isAt(turned.bones[4][1], 6, 6, 0) && isAt(turned.bones[4][0], 6, 6, 0));

    // The whole model is moved last, and the ways back stay those of the bones at rest.
    const Models::Matrix place = Models::Move(1, 2, 3) * Models::Turn(quarter) * Models::Scale(2, 2, 2);
    const Models::Bones rest = Models::GetBones(model);
    const Models::Bones moved = Models::GetBones(model, place);
    for (std::size_t i = 0; i < 3; i++) {
        CHECK(IsNear(moved.places[i], place * rest.places[i]) && IsNear(moved.back[i], rest.back[i]));
    }
}

// An animation changes the numbers it has curves for. The others stay, and so do materials it does not name.
static void Animates() {
    ModelBuilder builder;
    builder.textures = {{"t", 0x6757, 0x1401, 8, 8, 1, std::string(64, '\x40')}};
    MadeMaterial made;
    made.diffuse = 0x281E140A; // 10, 20, 30, 40
    made.textures = {{0, 1, {1, 1}, {0.5f, 0.25f}, 0.125f}, {0, 1, {3, 4}, {5, 6}, 7}};
    made.constants[1] = 0x44332211;
    made.lighting.isOn = true;
    made.lighting.emission = 0x04030201;
    made.lighting.highlights[0] = 0x14131211;
    made.lighting.highlights[1] = 0x24232221;
    builder.materials = {made, made};
    builder.shapes = {MakeRectangle(-1, -1, 1, 1)};
    builder.meshes = {{0, 0}, {0, 1}};
    Model model;
    CHECK(Assets::ReadModel(builder.Build(), model) == "");
    const Model atRest = model;

    const MadeCurve none;
    const auto line = [](float first, float last) { return MadeCurve{1, {{0, first}, {10, last}}}; };
    AnimationBuilder animation;
    animation.changes = {
        {1, 1, 0, {none, line(0, 1)}},
        {1, 1, 1, {line(1, 2), none}},
        {5, 1, 1, {line(0, 5)}},
        {6, 1, 1, {none, line(4, 8)}},
        {4, 1, 1, {none, line(0, 1), none, line(1, 3)}},
        {4, 1, 5, {line(1, 1), none, none, none}},
        {3, 1, 0, {line(0, 1), none, line(1, 0), none}},
        {7, 1, 0, {none, none, none, line(-1, -1)}},
        {8, 1, 0, {line(0.2f, 0.4f), none, none, none}},
        {9, 1, 0, {none, line(0.2f, 0.4f), none, none}},
        {10, 1, 0, {none, none, line(0.2f, 0.4f), none}},
        // What the model does not have, and textures
        {1, 1, 2, {line(1, 1), line(1, 1)}},
        {5, 1, 2, {line(1, 1)}},
        {6, 1, 2, {line(1, 1), line(1, 1)}},
        {4, 1, 6, {line(1, 1), line(1, 1), line(1, 1), line(1, 1)}},
        {4, 1, 7, {line(1, 1), line(1, 1), line(1, 1), line(1, 1)}},
        {3, 2, 0, {line(1, 1), line(1, 1), line(1, 1), line(1, 1)}},
        {2, 1, 0, {line(1, 1)}},
    };
    Assets::MaterialAnimation read;
    CHECK(Assets::ReadMaterialAnimation(animation.Build(), read) == "");
    Models::Animate(read, 5, model);

    const auto isSame = [](const auto& first, const auto& second) { return std::ranges::equal(first, second); };
    const Model::Material& moved = model.materials[1];
    const Model::Material& before = atRest.materials[1];
    const auto is = [](const float (&numbers)[2], float x, float y) { return numbers[0] == x && numbers[1] == y; };
    CHECK(is(moved.coordinates[0].translation, 0.5f, 0.5f) && is(moved.coordinates[1].translation, 1.5f, 6));
    CHECK(moved.coordinates[0].rotation == 0.125f && moved.coordinates[1].rotation == 2.5f);
    CHECK(is(moved.coordinates[0].scale, 1, 1) && is(moved.coordinates[1].scale, 3, 6));
    CHECK(moved.constants[1] == 0xFF337F11 && moved.constants[5] == 0xFF && moved.constants[0] == before.constants[0]);
    CHECK(moved.stages.size() == 1 && moved.stages[0].sources == before.stages[0].sources);
    // Half of 255 is 127, because what is behind the point is cut off.
    const auto isColor = [](const float (&color)[4], const std::array<int, 4>& expected) {
        for (int i = 0; i < 4; i++) {
            if (std::abs(color[i] * 255 - static_cast<float>(expected[i])) > 1e-3f) {
                std::fprintf(stderr, "number %d is %g\n", i, color[i] * 255);
                return false;
            }
        }
        return true;
    };
    CHECK(isColor(moved.diffuse, {127, 20, 127, 40}) && isColor(moved.lighting.emission, {1, 2, 76, 4}));
    CHECK(isColor(moved.lighting.highlights[0], {76, 0x12, 0x13, 0x14}));
    CHECK(isColor(moved.lighting.highlights[1], {0x21, 76, 0x23, 0x24}));
    CHECK(moved.ambient[0] == before.ambient[0] && moved.ambient[3] == 0 && before.ambient[3] != 0);

    const Model::Material& other = model.materials[0];
    CHECK(is(other.coordinates[0].translation, 0.5f, 0.25f) && isSame(other.diffuse, atRest.materials[0].diffuse));
    CHECK(isSame(other.constants, atRest.materials[0].constants) && other.coordinates[1].rotation == 7);

    // From any frame to any other, without what was there before
    Models::Animate(read, 0, model);
    CHECK(is(moved.coordinates[1].translation, 1, 6) && moved.constants[1] == 0xFF330011);
    CHECK(isColor(moved.diffuse, {0, 20, 255, 40}));
}

// What can't be drawn right is named.
static void Missing() {
    const auto check = [](const std::function<void(ModelBuilder&)>& change, const std::string& expected) {
        ModelBuilder builder;
        builder.textures = {{"t", 0x6757, 0x1401, 8, 8, 1, std::string(64, '\x40')}};
        builder.materials = {{}};
        builder.materials[0].textures = {{}};
        builder.shapes = {MakeRectangle(-1, -1, 1, 1)};
        builder.meshes = {{0, 0}};
        change(builder);
        Model model;
        CHECK(Assets::ReadModel(builder.Build(), model) == "");
        CHECK(Models::GetMissing(model) == expected);
    };
    check([](ModelBuilder&) {}, "");
    check([](ModelBuilder& builder) {
        builder.materials[0].hasFog = true;
        builder.materials[0].lighting.isOn = true;
    }, "");
    check([](ModelBuilder& builder) {
        builder.materials[0].hasVertexLighting = true;
        builder.materials[0].stages[0].buffer = 0x8578;
        builder.materials[0].depthOffset = 1;
        builder.materials[0].textures[0].kind = 4;
        builder.bones[0].rotation[1] = 1;
        builder.shapes[0].skinning = 2;
    }, "");
    check([](ModelBuilder& builder) { builder.materials[0].textures[0].kind = 2; },
          "a kind of texture coordinates");
    // A material that nothing is drawn with does not matter.
    check([](ModelBuilder& builder) {
        builder.materials.push_back(builder.materials[0]);
        builder.materials[1].textures[0].kind = 2;
    }, "");
}

static void WriteFile(const fs::path& path, const std::string& data) {
    fs::create_directories(path.parent_path());
    CHECK(std::ofstream(path, std::ios::binary) << data);
}

// Each case has a folder of its own, because they run at the same time.
static fs::path MakeFolder(const std::string& name, const ModelBuilder& builder) {
    const fs::path folder = "made_up_models_" + name;
    fs::remove_all(folder);
    // The logo is not the only model.
    ModelBuilder other = MakeFull();
    other.name = "other";
    Assets::Archive archive;
    archive.types = {{"cmb", {0, 1}}};
    archive.files = {{"a", "a.cmb", other.Build()}, {"b", "b.cmb", builder.Build()}};
    const std::pair<const char*, std::string> files[] = {
        {"actors/zelda2_mag.gar.lzs", Assets::WriteArchive(archive)},
        {"shaders/GzwShader.shbin", BuildModelShader()},
    };
    std::string manifest = std::string("imamura-game 2\n") + Assets::kUsa11.id + "\n";
    for (const auto& [path, data] : files) {
        WriteFile(folder / "romfs" / path, data);
        manifest += std::to_string(data.size()) + " /" + path + "\n";
    }
    WriteFile(folder / "manifest.txt", manifest);
    return folder;
}

struct Color {
    int red, green, blue;
};
constexpr Color kBackground = {0x3A, 0x42, 0x56};
constexpr Color kRed = {255, 0, 0}, kGreen = {0, 255, 0}, kBlue = {0, 0, 255}, kWhite = {255, 255, 255};

static MadeMaterial MakePlain(Color color, int alpha = 255) {
    MadeMaterial material;
    material.diffuse = static_cast<unsigned>(color.red | color.green << 8 | color.blue << 16) |
                       static_cast<unsigned>(alpha) << 24;
    return material;
}

// The viewer with a model in it. The models here are 22 high and in the middle, so a pixel is a tenth of a unit.
class Shown {
public:
    Shown(const char* name, ModelBuilder builder) {
        OpenDevice();
        // Two thin lines that make every model as large
        const int material = static_cast<int>(builder.materials.size());
        builder.materials.push_back(MakePlain(kWhite));
        for (const float y : {-240 / 22.f, 240 / 22.f}) {
            builder.meshes.push_back({static_cast<int>(builder.shapes.size()), material});
            builder.shapes.push_back(MakeRectangle(-1, y > 0 ? y - 0.1f : y, 1, y > 0 ? y : y + 0.1f));
        }
        const std::string error = viewer.Load(MakeFolder(name, builder) / "romfs");
        if (!error.empty()) {
            std::fprintf(stderr, "%s\n", error.c_str());
        }
        CHECK(error.empty());
    }

    // The place is in the model's units, with the middle of the screen as 0, 0 and y up.
    bool Has(float x, float y, Color expected, int tolerance = 1) const {
        const int column = 200 + static_cast<int>(std::floor(x * 10));
        const int row = 120 - static_cast<int>(std::floor(y * 10)) - 1;
        const unsigned char* pixel = &viewer.GetPixels()[(static_cast<std::size_t>(row) * kTopWidth + column) * 4];
        const bool isSame = std::abs(pixel[0] - expected.red) <= tolerance &&
                            std::abs(pixel[1] - expected.green) <= tolerance &&
                            std::abs(pixel[2] - expected.blue) <= tolerance;
        if (!isSame) {
            std::fprintf(stderr, "%g, %g is %d %d %d and not %d %d %d\n", x, y, pixel[0], pixel[1], pixel[2],
                         expected.red, expected.green, expected.blue);
        }
        return isSame;
    }

    void Hold(SDL_Scancode key, int frames) {
        for (const bool isDown : {true, false}) {
            SDL_Event event{};
            event.type = isDown ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
            event.key.scancode = key;
            event.key.down = isDown;
            CHECK(SDL_PushEvent(&event));
            for (int i = 0; i < (isDown ? frames : 1); i++) {
                CHECK(UpdateWindow() && viewer.RunFrame());
            }
        }
    }

    Models::Viewer viewer;
};

// Up is up, right is right, and what a bone moves and scales is where it should be.
static void Places() {
    ModelBuilder builder;
    builder.bones = {{}, {0, 2, 5, -4, 0}, {1, 0.5f, 2, 0, 0}};
    builder.materials = {MakePlain(kRed), MakePlain(kGreen), MakePlain(kBlue)};
    builder.shapes = {MakeRectangle(-10, 2, -5, 8), MakeRectangle(-1, -1, 1, 1, 0, 1),
                      MakeRectangle(-1, -1, 1, 1, 0, 2)};
    builder.meshes = {{0, 0}, {1, 1}, {2, 2}};
    const Shown shown("places", builder);
    CHECK(shown.Has(-9.9f, 7.9f, kRed) && shown.Has(-5.1f, 2.1f, kRed) && shown.Has(-10.2f, 5, kBackground));
    CHECK(shown.Has(-7, 8.2f, kBackground) && shown.Has(7, 5, kBackground) && shown.Has(-7, -5, kBackground));
    CHECK(shown.Has(3.1f, -4, kGreen) && shown.Has(6.9f, -2.1f, kGreen) && shown.Has(2.8f, -4, kBackground));
    // The last bone is 2 of the other one's units from it, and as large as it is without a scale.
    CHECK(shown.Has(8.1f, -4, kBlue) && shown.Has(9.9f, -3.1f, kBlue) && shown.Has(7.8f, -4, kBackground));
    CHECK(shown.Has(9, -2.8f, kBackground));
}

// A bone turns around x, then y, then z, and takes others with it. One that keeps its own size does not grow with the
// bone it is on, but is as far away as if it did.
static void TurnedBones() {
    constexpr float kQuarter = 3.14159265f / 2;
    ModelBuilder builder;
    builder.bones = {{},
                     {0, 1, -9, 0, 0, {kQuarter, kQuarter, 0}},
                     {0, 1, 0, 0, 0, {0, 0, kQuarter}},
                     {2, 1, 5, -3, 0},
                     {0, 2, 8, 0, 0, {0, 0, kQuarter}},
                     {4, 1, 3, 0, 0, {0, 0, 0}, true},
                     {5, 1, 0, 3, 0}};
    builder.materials = {MakePlain(kRed), MakePlain(kGreen), MakePlain(kBlue)};
    // The first one lies on the side: its y goes to z and then to x, and its z goes down.
    builder.shapes = {MakeRectangle(0, 0, 1, 4, 0, 1), MakeRectangle(0, 0, 4, 1, 0, 3),
                      MakeRectangle(-1, -1, 1, 1, 0, 5), MakeRectangle(-1, -1, 1, 1, 0, 6)};
    const float onTheSide[4][3] = {{0, 0, 0}, {0, 0, -2}, {0, 4, -2}, {0, 4, 0}};
    for (int i = 0; i < 4; i++) {
        std::ranges::copy(onTheSide[i], builder.shapes[0].vertices[i].position);
    }
    builder.materials[0].sides = 3;
    builder.meshes = {{0, 0}, {1, 1}, {2, 2}, {3, 2}};
    const Shown shown("turned_bones", builder);
    CHECK(shown.Has(-8.9f, 0.1f, kRed) && shown.Has(-5.1f, 1.9f, kRed) && shown.Has(-9.2f, 1, kBackground));
    CHECK(shown.Has(-4.8f, 1, kBackground) && shown.Has(-7, 2.2f, kBackground) && shown.Has(-7, -0.2f, kBackground));
    // From 5, -3 to 9, -2 and then a quarter turn to the left
    CHECK(shown.Has(2.9f, 5.1f, kGreen) && shown.Has(2.1f, 8.9f, kGreen) && shown.Has(1.8f, 7, kBackground));
    CHECK(shown.Has(3.2f, 7, kBackground) && shown.Has(2.5f, 4.8f, kBackground) && shown.Has(2.5f, 9.2f, kBackground));
    // 6 up, but only 2 wide, and then 3 to the left
    CHECK(shown.Has(7.1f, 5.1f, kBlue) && shown.Has(8.9f, 6.9f, kBlue) && shown.Has(9.2f, 6, kBackground));
    CHECK(shown.Has(8, 7.2f, kBackground) && shown.Has(8, 4.8f, kBackground) && shown.Has(6.5f, 6, kBackground));
    CHECK(shown.Has(4.1f, 6, kBlue) && shown.Has(5.9f, 6, kBlue) && shown.Has(3.8f, 6, kBackground));
}

// Each vertex goes with its own bone, or partly with one and partly with another.
static void SeveralBones() {
    ModelBuilder builder;
    // The last one is far away, but no vertex goes with it.
    builder.bones = {{}, {-1, 1, -8, 0, 0}, {-1, 2, 0, 4, 0}, {-1, 1, 0, 90, 0}};
    builder.materials = {MakePlain(kRed), MakePlain(kGreen)};
    MadeShape own = MakeRectangle(0, 0, 1, 1);
    own.bones = {3, 1, 2};
    own.skinning = 1;
    own.vertices[0].bones[0] = own.vertices[1].bones[0] = 1;
    own.vertices[2].bones[0] = own.vertices[3].bones[0] = 2;
    own.vertices.insert(own.vertices.begin(), MadeVertex{{50, 0, 0}, {}}); // no triangle has it, so it does not count
    for (int& index : own.indices) {
        index++;
    }
    MadeShape shared = MakeRectangle(6, -6, 8, 0);
    shared.bones = {1, 2};
    shared.skinning = 2;
    shared.vertices.push_back({{8, 6, 0}, {}});
    shared.vertices.push_back({{6, 6, 0}, {}});
    shared.indices = {0, 1, 2, 0, 2, 3, 3, 2, 4, 3, 4, 5};
    for (int i = 2; i < 6; i++) { // half with each bone in the middle, and all with the second one at the top
        MadeVertex& vertex = shared.vertices[i];
        vertex.bones[1] = 1;
        vertex.weights[0] = i < 4 ? 50 : 0;
        vertex.weights[1] = 100 - vertex.weights[0];
    }
    builder.shapes = {own, shared};
    builder.meshes = {{0, 0}, {1, 1}};
    const Shown shown("several_bones", builder);
    // The lower side is from -8, 0 to -7, 0, and the upper one, which is twice as long, from 0, 6 to 2, 6.
    CHECK(shown.Has(-7.7f, 0.1f, kRed) && shown.Has(1.6f, 5.9f, kRed) && shown.Has(-3.3f, 3, kRed));
    CHECK(shown.Has(-6.5f, 0.1f, kBackground) && shown.Has(-0.6f, 5.9f, kBackground));
    CHECK(shown.Has(-3.3f, 6.2f, kBackground) && shown.Has(2.4f, 5.9f, kBackground));
    // At rest the weights change nothing.
    for (const float y : {-5.9f, 0.1f, 5.9f}) {
        CHECK(shown.Has(6.1f, y, kGreen) && shown.Has(7.9f, y, kGreen) && shown.Has(8.2f, y, kBackground));
    }

    // A vertex whose bone is not there does not make the model larger.
    ModelBuilder damaged = builder;
    damaged.shapes[0].vertices.back().bones[0] = 200;
    CHECK(Shown("several_bones", damaged).Has(7.9f, 5.9f, kGreen));

    // Moved 6 to the left, the second bone takes the upper end with it, and the middle half of the way.
    const std::string data = builder.Build();
    Model model;
    CHECK(Assets::ReadModel(data, model) == "");
    Models::Bones bones = Models::GetBones(model);
    bones.places[2] = Models::Move(-6, 0, 0) * bones.places[2];
    Models::Picture picture;
    CHECK(picture.Load("made_up_models_several_bones/romfs") == "");
    const Models::PlacedModel placed{&model, &bones, picture.AddFile(data), {}};
    CHECK(picture.Draw({&placed, 1}, {Models::Move(0, 0, -100), 0.24f, 50, 150}, {}, 0x000000FF));
    const auto isGreen = [&](float x, float y) {
        const int column = 200 + static_cast<int>(std::floor(x * 10));
        const int row = 120 - static_cast<int>(std::floor(y * 10)) - 1;
        return picture.GetPixels()[(static_cast<std::size_t>(row) * kTopWidth + column) * 4 + 1] == 255;
    };
    CHECK(isGreen(6.2f, -5.9f) && isGreen(7.8f, -5.9f) && !isGreen(5.7f, -5.9f) && !isGreen(8.2f, -5.9f));
    CHECK(isGreen(3.2f, 0) && isGreen(4.8f, 0) && !isGreen(2.8f, 0) && !isGreen(5.2f, 0));
    CHECK(isGreen(0.2f, 5.9f) && isGreen(1.8f, 5.9f) && !isGreen(-0.2f, 5.9f) && !isGreen(2.2f, 5.9f));
}

// Of two surfaces in the same place the first one stays, unless the other one is brought nearer.
static void DepthOffsets() {
    ModelBuilder builder;
    builder.materials.assign(4, MakePlain(kRed));
    for (int i = 0; i < 4; i++) {
        builder.materials[i].isDepthWritten = true;
    }
    builder.materials[1].diffuse = builder.materials[2].diffuse = builder.materials[3].diffuse = 0xFF00FF00;
    builder.materials[2].depthOffset = -256;
    builder.materials[3].depthOffset = 256;
    for (int i = 0; i < 3; i++) {
        const float left = -12 + 8.f * static_cast<float>(i);
        builder.shapes.push_back(MakeRectangle(left, -4, left + 6, 4));
        builder.shapes.push_back(MakeRectangle(left, 0, left + 6, 4, i == 2 ? 0.0001f : 0));
        builder.meshes.push_back({2 * i, 0});
        builder.meshes.push_back({2 * i + 1, i + 1});
    }
    const Shown shown("depth_offsets", builder);
    for (const float x : {-9.f, -1.f, 7.f}) {
        CHECK(shown.Has(x, -2, kRed));
    }
    CHECK(shown.Has(-9, 2, kRed) && shown.Has(-1, 2, kGreen) && shown.Has(7, 2, kRed));
}

// The third stage takes the red of the first one, which the second one keeps for it. Alpha is kept on its own.
static void KeptColors() {
    ModelBuilder builder;
    MadeMaterial material = MakePlain(kWhite);
    const auto takes = [](unsigned source, unsigned constant, unsigned buffer) {
        return MadeStage{0x1E01, {source, 0x8577, 0x8577}, 0x1E01, {source, 0x8577, 0x8577}, buffer, constant, buffer};
    };
    material.constants[0] = 0xFF0000FF;
    material.constants[1] = 0x6600FF00;
    material.isBlended = true;
    material.stages = {takes(0x8576, 0, 0x8579), takes(0x8576, 1, 0x8578), takes(0x8579, 0, 0x8579)};
    builder.materials.assign(3, material);
    builder.materials[1].stages.resize(2);                 // the green one itself, which is two fifths there
    builder.materials[2].stages[2].alphaSources[0] = 0x8578; // the red of the first stage, the alpha of the second
    for (int i = 0; i < 3; i++) {
        const float left = -12 + 8.f * static_cast<float>(i);
        builder.shapes.push_back(MakeRectangle(left, -4, left + 6, 4));
        builder.meshes.push_back({i, i});
    }
    const Shown shown("kept_colors", builder);
    CHECK(shown.Has(-9, 0, kRed) && shown.Has(-1, 0, {35, 142, 52}) && shown.Has(7, 0, {137, 40, 52}));
}

// Without depth the order decides, and with it the distance does.
static void Order() {
    ModelBuilder builder;
    builder.materials = {MakePlain(kRed), MakePlain(kGreen), MakePlain(kRed), MakePlain(kGreen)};
    builder.materials[2].isDepthWritten = builder.materials[3].isDepthWritten = true;
    builder.shapes = {MakeRectangle(-8, -4, -2, 4, 0.05f),  MakeRectangle(-6, -4, 0, 4, -0.05f),
                      MakeRectangle(2, 0, 6, 4, 0.05f),     MakeRectangle(4, 0, 8, 4, -0.05f),
                      MakeRectangle(4, -5, 8, -1, -0.05f), MakeRectangle(2, -5, 6, -1, 0.05f)};
    builder.meshes = {{0, 0}, {1, 1}, {2, 2}, {3, 3}, {4, 3}, {5, 2}};
    const Shown shown("order", builder);
    CHECK(shown.Has(-7, 0, kRed) && shown.Has(-4, 0, kGreen) && shown.Has(-1, 0, kGreen));
    CHECK(shown.Has(3, 2, kRed) && shown.Has(5, 2, kRed) && shown.Has(7, 2, kGreen));
    CHECK(shown.Has(3, -3, kRed) && shown.Has(5, -3, kRed) && shown.Has(7, -3, kGreen));
}

static void Blending() {
    ModelBuilder builder;
    builder.materials = {MakePlain(kWhite, 102), MakePlain({100, 20, 0}, 255)};
    builder.materials[0].isBlended = builder.materials[1].isBlended = true;
    builder.materials[1].factors[1] = 1; // adds
    builder.shapes = {MakeRectangle(-8, -4, -2, 4), MakeRectangle(2, -4, 8, 4)};
    builder.meshes = {{0, 0}, {1, 1}};
    const Shown shown("blending", builder);
    CHECK(shown.Has(-5, 0, {137, 142, 154}) && shown.Has(5, 0, {158, 86, 86}));
}

// Only the front of a shape shows, unless the material has both sides.
static void Sides() {
    ModelBuilder builder;
    builder.materials = {MakePlain(kRed), MakePlain(kGreen), MakePlain(kBlue)};
    builder.materials[1].sides = 0;
    builder.materials[2].sides = 3;
    for (int i = 0; i < 6; i++) {
        const float left = -12 + 4.f * static_cast<float>(i);
        builder.shapes.push_back(MakeRectangle(left, -4, left + 3, 4));
        if (i % 2 != 0) {
            builder.shapes[i].indices = {0, 2, 1, 0, 3, 2};
        }
        builder.meshes.push_back({i, i / 2});
    }
    const Shown shown("sides", builder);
    CHECK(shown.Has(-11, 0, kRed) && shown.Has(-7, 0, kBackground));
    CHECK(shown.Has(-3, 0, kBackground) && shown.Has(1, 0, kGreen));
    CHECK(shown.Has(5, 0, kBlue) && shown.Has(9, 0, kBlue));
}

// The four corners of the texture have different colours, and the stages use the material's constant.
static void Textures() {
    const Color corners[2][2] = {{kRed, kGreen}, {kBlue, kWhite}}; // the first row is the one at the top
    std::string pixels;
    for (int i = 0; i < 64; i++) {
        const int x = (i & 1) | (i >> 1 & 2) | (i >> 2 & 4);
        const int y = (i >> 1 & 1) | (i >> 2 & 2) | (i >> 3 & 4);
        const Color& color = corners[y / 4][x / 4];
        for (const int part : {255, color.blue, color.green, color.red}) {
            pixels.push_back(static_cast<char>(part));
        }
    }
    ModelBuilder builder;
    builder.textures = {{"corners", 0x6752, 0x1401, 8, 8, 1, pixels}};
    const MadeStage takesTexture = {0x1E01, {0x84C0, 0x8577, 0x8577}, 0x1E01, {0x84C0, 0x8577, 0x8577}};
    const MadeStage timesConstant = {0x2100, {0x8578, 0x8576, 0x8577}, 0x1E01, {0x8578, 0x8577, 0x8577}, 0x8579, 3};
    MadeMaterial material = MakePlain({1, 2, 3});
    material.stages = {takesTexture};
    material.textures = {{}};
    builder.materials.assign(4, material);
    builder.materials[1].textures[0].scale[0] = 2;
    builder.materials[2].textures[0].translation[0] = 0.25f;
    builder.materials[3].textures[0].rotation = 3.14159265f / 2;
    builder.materials[3].stages.push_back(timesConstant);
    builder.materials[3].constants[3] = 0xFF80FF00;
    for (int i = 0; i < 4; i++) {
        const float left = -16 + 8.f * static_cast<float>(i);
        builder.shapes.push_back(MakeRectangle(left, -4, left + 8, 4));
        builder.meshes.push_back({i, i});
    }
    const Shown shown("textures", builder);
    CHECK(shown.Has(-14, 2, kRed) && shown.Has(-10, 2, kGreen) && shown.Has(-14, -2, kBlue));
    CHECK(shown.Has(-10, -2, kWhite));
    CHECK(shown.Has(-7, 2, kRed) && shown.Has(-5, 2, kGreen) && shown.Has(-3, 2, kRed) && shown.Has(-1, 2, kGreen));
    CHECK(shown.Has(1, 2, kGreen) && shown.Has(4, 2, kRed) && shown.Has(7, 2, kGreen) && shown.Has(4, -2, kBlue));
    // A quarter turn, and without red and half of the blue
    CHECK(shown.Has(10, 2, {0, 0, 128}) && shown.Has(14, 2, {0, 0, 0}));
    CHECK(shown.Has(10, -2, {0, 255, 128}) && shown.Has(14, -2, kGreen));
}

// A texture that is made from the place a surface is in stays there when the camera moves.
static void Projected() {
    std::string pixels;
    for (int i = 0; i < 64; i++) {
        const int x = (i & 1) | (i >> 1 & 2) | (i >> 2 & 4);
        for (const int part : {255, 0, x < 4 ? 0 : 255, x < 4 ? 255 : 0}) {
            pixels.push_back(static_cast<char>(part));
        }
    }
    ModelBuilder builder;
    builder.textures = {{"halves", 0x6752, 0x1401, 8, 8, 1, pixels}};
    MadeMaterial material = MakePlain(kWhite);
    material.stages = {{0x1E01, {0x84C0, 0x8577, 0x8577}, 0x1E01, {0x84C0, 0x8577, 0x8577}}};
    material.textures = {{0, 4, {1 / 16.f, 1 / 16.f}}};
    builder.materials = {material};
    builder.materials[0].sides = 3;
    builder.shapes = {MakeRectangle(-6, -4, 6, 4)};
    builder.meshes = {{0, 0}};
    Shown shown("projected", builder);
    CHECK(shown.Has(-5, 0, kRed) && shown.Has(-1, 0, kRed) && shown.Has(1, 0, kGreen) && shown.Has(5, 0, kGreen));
    shown.Hold(SDL_SCANCODE_D, 105); // half a turn
    CHECK(shown.Has(-5, 0, kGreen) && shown.Has(-1, 0, kGreen) && shown.Has(1, 0, kRed) && shown.Has(5, 0, kRed));
}

static void VertexColors() {
    ModelBuilder builder;
    builder.materials = {MakePlain(kRed)};
    builder.shapes = {MakeRectangle(-4, -4, 4, 4)};
    builder.shapes[0].hasColors = true;
    for (MadeVertex& vertex : builder.shapes[0].vertices) {
        vertex.color[0] = 40;
        vertex.color[1] = vertex.position[0] > 0 ? 200 : 100;
    }
    builder.meshes = {{0, 0}};
    const Shown shown("vertex_colors", builder);
    CHECK(shown.Has(-3.9f, 0, {40, 101, 255}, 2) && shown.Has(0, 0, {40, 150, 255}, 2));
}

// The surface faces the viewer, and the light is 0.7 / root of 1.01 towards it.
static void Lights() {
    ModelBuilder builder;
    builder.curves = {{{0, 0, 0, 1 / 256.f}, {256, 1, 1 / 256.f, 0}}, {{0, 0.25f, 0, 0}}};
    const auto takes = [](unsigned source) {
        return MadeStage{0x1E01, {source, 0x8577, 0x8577}, 0x1E01, {source, 0x8577, 0x8577}};
    };
    MadeMaterial diffuse = MakePlain({255, 128, 0});
    diffuse.lighting = {.isOn = true, .emission = 0x140000};
    diffuse.stages = {takes(0x6210)};
    MadeMaterial highlight = MakePlain(kRed);
    highlight.lighting = {.isOn = true, .highlights = {0xFF00FFFF, 0}};
    highlight.stages = {takes(0x6211)};
    MadeMaterial curved = highlight;
    curved.lighting.switches[1] = true; // the first table
    curved.lighting.tables[0] = {0, 0x62A3};
    MadeMaterial other = curved;
    other.lighting.tables[0].curve = 1;
    builder.materials = {diffuse, highlight, curved, other};
    for (int i = 0; i < 4; i++) {
        const float left = -16 + 8.f * static_cast<float>(i);
        builder.shapes.push_back(MakeRectangle(left, -4, left + 6, 4));
        builder.meshes.push_back({i, i});
    }
    const Shown shown("lights", builder);
    CHECK(shown.Has(-13, 0, {127 + 111, 127 + 56, 127 + 20}, 2));
    CHECK(shown.Has(-5, 0, {254, 254, 0}, 2) && shown.Has(3, 0, {177, 177, 0}, 2));
    CHECK(shown.Has(11, 0, {64, 64, 0}, 2));
}

// The light is 0.7 towards the surface and 160 bright, and the even one is 128.
static void VertexLights() {
    ModelBuilder builder;
    builder.materials = {MakePlain({255, 128, 0}), MakePlain({255, 128, 0})};
    builder.materials[1].hasVertexLighting = true;
    builder.shapes = {MakeRectangle(-8, -4, -2, 4), MakeRectangle(2, -4, 8, 4)};
    builder.meshes = {{0, 0}, {1, 1}};
    const Shown shown("vertex_lights", builder);
    CHECK(shown.Has(-5, 0, {255, 128, 0}) && shown.Has(5, 0, {128 + 112, 128 + 56, 128}, 2));
}

// A turns the fog on. In the middle of the model half of the colour is left.
static void Fog() {
    ModelBuilder builder;
    builder.materials = {MakePlain(kRed), MakePlain(kRed)};
    builder.materials[1].hasFog = true;
    builder.shapes = {MakeRectangle(-8, -4, -2, 4), MakeRectangle(2, -4, 8, 4)};
    builder.meshes = {{0, 0}, {1, 1}};
    Shown shown("fog", builder);
    CHECK(shown.Has(-5, 0, kRed) && shown.Has(5, 0, kRed));
    shown.Hold(SDL_SCANCODE_K, 2);
    CHECK(shown.Has(-5, 0, kRed) && shown.Has(5, 0, {157, 33, 43}, 2));
    shown.Hold(SDL_SCANCODE_K, 2);
    CHECK(shown.Has(5, 0, kRed));
}

// Another file and another model than the logo
static void Chooses() {
    OpenDevice();
    ModelBuilder builder;
    builder.materials = {MakePlain(kRed)};
    builder.shapes = {MakeRectangle(-1, -1, 1, 1)};
    builder.meshes = {{0, 0}};
    const fs::path files = MakeFolder("chooses", builder) / "romfs";
    Models::Viewer viewer;
    const std::string archive = Models::kLogoFile;
    CHECK(viewer.Load(files, archive, "other") == "" && viewer.GetModel().name == "other");
    CHECK(viewer.Load(files, archive, "") == "" && viewer.GetModel().name == "other"); // the first one
    CHECK((viewer.GetNames() == std::vector<std::string>{"other", "title_logo"}));
    CHECK(viewer.Load(files, archive, "third") == archive + " has no model with the name third");
    CHECK(viewer.GetNames().size() == 2);
    builder.name = "alone";
    WriteFile(files / "alone.cmb", builder.Build());
    CHECK(viewer.Load(files, "alone.cmb", "") == "" && viewer.GetModel().name == "alone");
    WriteFile(files / "empty.gar", Assets::WriteArchive({}));
    CHECK(viewer.Load(files, "empty.gar", "") == "empty.gar has no models");
    CHECK(viewer.Load(files, "none.gar", "") == "none.gar can't be read");
}

// The Circle Pad turns the model, X and Y change its size, and Start puts it back.
static void Turns() {
    ModelBuilder builder;
    builder.materials = {MakePlain(kRed), MakePlain(kGreen)};
    builder.shapes = {MakeRectangle(-8, -4, -4, 4), MakeRectangle(4, -4, 8, 4)};
    builder.shapes[1].indices = {0, 2, 1, 0, 3, 2}; // seen from behind
    builder.meshes = {{0, 0}, {1, 1}};
    Shown shown("turns", builder);
    CHECK(shown.Has(-6, 0, kRed) && shown.Has(6, 0, kBackground));
    shown.Hold(SDL_SCANCODE_D, 105); // half a turn, at 0.03 a frame
    CHECK(shown.Has(-6, 0, kGreen) && shown.Has(6, 0, kBackground));
    shown.Hold(SDL_SCANCODE_RETURN, 1);
    CHECK(shown.Has(-6, 0, kRed) && shown.Has(6, 0, kBackground));
    CHECK(shown.Has(-10, 0, kBackground));
    shown.Hold(SDL_SCANCODE_I, 20); // 1.5 times as large
    CHECK(shown.Has(-10, 0, kRed) && shown.Has(-5, 0, kBackground));
    shown.Hold(SDL_SCANCODE_RETURN, 1);
    // What is at the front goes right and up: the red one's near edge gets larger.
    shown.Hold(SDL_SCANCODE_D, 20);
    CHECK(shown.Has(-6, 4.2f, kRed) && shown.Has(-8, 0, kBackground));
}

// What stops the viewer from loading is said.
static void Refused() {
    OpenDevice();
    ModelBuilder builder;
    builder.materials = {MakePlain(kRed)};
    builder.shapes = {MakeRectangle(-1, -1, 1, 1)};
    builder.meshes = {{0, 0}};
    Models::Viewer viewer;
    CHECK(viewer.Load("no_such_folder") == "shaders/GzwShader.shbin can't be read");
    ModelBuilder other = builder;
    other.name = "not_the_logo";
    CHECK(viewer.Load(MakeFolder("refused", other) / "romfs") == "actors/zelda2_mag.gar.lzs has no model with the name title_logo");
    other = builder;
    other.textures = {{"t", 0x6757, 0x1401, 8, 8, 1, std::string(64, '\x40')}};
    other.materials[0].textures = {{0, 2}};
    CHECK(viewer.Load(MakeFolder("refused", other) / "romfs") ==
          "the model needs a kind of texture coordinates, which this program does not have");
    // What the library does not have is left to it to name.
    other = builder;
    other.materials[0].stages[0].sources[0] = 0x84C3; // a procedural texture
    CHECK(viewer.Load(MakeFolder("refused", other) / "romfs") == "the model can't be drawn");
}

// The player's own copy, which IMAMURA_IMAGE names. The checks of it print counts only.
static Image* OpenCopy() {
    const char* path = std::getenv("IMAMURA_IMAGE");
    if (!path || !*path) {
        Skip("IMAMURA_IMAGE is not set");
    }
    const char* error = nullptr;
    Image* image = OpenImage(path, &error);
    CHECK(image && Assets::CheckVersion(image, Assets::kUsa11) == "");
    return image;
}

static std::string ReadUnpacked(Image* image, int index) {
    std::string data(GetImageFileSize(image, index), '\0'), unpacked;
    CHECK(ReadImageFile(image, index, 0, data.data(), data.size()));
    if (!Assets::IsPacked(data)) {
        return data;
    }
    CHECK(Assets::Unpack(data, unpacked) == "");
    return unpacked;
}

static void Logo() {
    Image* image = OpenCopy();
    OpenDevice();
    const fs::path folder = "local_test_logo";
    for (int i = 0; i < GetImageFileCount(image); i++) {
        const std::string name = GetImageFilePath(image, i);
        if (name != "/actors/zelda2_mag.gar.lzs" && name != "/shaders/GzwShader.shbin") {
            continue;
        }
        WriteFile(folder / name.substr(1), ReadUnpacked(image, i));
    }
    CloseImage(image);
    Models::Viewer viewer;
    const std::string result = viewer.Load(folder);
    fs::remove_all(folder);
    std::fprintf(stderr, "%s", result.c_str());
    CHECK(result.empty());

    const Model& model = viewer.GetModel();
    int covered = 0;
    for (std::size_t i = 0; i < viewer.GetPixels().size(); i += 4) {
        const unsigned char* pixel = &viewer.GetPixels()[i];
        covered += pixel[0] != kBackground.red || pixel[1] != kBackground.green || pixel[2] != kBackground.blue;
    }
    std::printf("%zu draws, %zu materials, %zu textures, %zu bones, %d pixels covered\n", model.meshes.size(),
                model.materials.size(), model.textures.size(), model.bones.size(), covered);
    std::fflush(stdout);
    CHECK(model.meshes.size() == 12 && model.materials.size() == 8 && model.textures.size() == 9);
    CHECK(model.bones.size() == 13 && covered > 20000 && covered < 60000);
}

static void MakeForProgram() {
    ModelBuilder builder;
    builder.materials = {MakePlain(kRed)};
    builder.shapes = {MakeRectangle(-1, -1, 1, 1)};
    builder.meshes = {{0, 0}};
    MakeFolder("program", builder);
}

// Draws every model that needs nothing that is missing, with lights and fog around it. The library has all it needs.
static void All() {
    Image* image = OpenCopy();
    OpenDevice();
    std::string shaders;
    for (int i = 0; i < GetImageFileCount(image); i++) {
        if (std::string_view(GetImageFilePath(image, i)) == "/shaders/GzwShader.shbin") {
            shaders = ReadUnpacked(image, i);
        }
    }
    const unsigned address = kMainMemory + 0x400000;
    const Models::Camera camera = {Models::Move(0, 0, -200), 1, 1, 400};
    Models::Surroundings surroundings = MakeSurroundings();
    surroundings.fogFarthest = 400;
    int drawn = 0, others = 0, rooms = 0, several = 0;
    for (int i = 0; i < GetImageFileCount(image); i++) {
        char start[4];
        CHECK(ReadImageFile(image, i, 0, start, 4));
        if (!Assets::IsPacked({start, 4}) && !Assets::CanHoldTextures({start, 4})) {
            continue;
        }
        const std::string data = ReadUnpacked(image, i);
        for (std::size_t at = data.find("cmb "); at != std::string::npos; at = data.find("cmb ", at + 4)) {
            if (!Assets::Contains(data, at, 0x48) || Assets::Read32(data, at + 8) != 10) {
                continue; // these letters are in names, too
            }
            const std::string_view file = std::string_view(data).substr(at, Assets::Read32(data, at + 4));
            Model model;
            CHECK(Assets::ReadModel(file, model) == "");
            if (!Models::GetMissing(model).empty()) {
                others++;
                continue;
            }
            const unsigned size = static_cast<unsigned>(file.size());
            void* memory = GetGraphicsMemory(address, size);
            CHECK(memory);
            std::memcpy(memory, file.data(), size);
            FlushGraphicsMemory(address, size);
            CommandWriter writer(kMainMemory, 0x400000);
            const Models::Bones bones = Models::GetBones(model);
            const Models::PlacedModel placed{&model, &bones, address, {}};
            CHECK(Models::WriteModels(writer, {&placed, 1}, shaders, camera, surroundings));
            const unsigned listSize = writer.Finish();
            if (!listSize || !RunCommandList(kMainMemory, listSize) || GetMissingFeature(0)) {
                std::fprintf(stderr, "file %d, %s: %s\n", i, model.name.c_str(),
                             GetMissingFeature(0) ? GetMissingFeature(0) : "not drawn");
                CHECK(false);
            }
            drawn++;
            rooms += data.starts_with("ZSI");
            several += std::ranges::any_of(model.shapes, [](const Model::Shape& shape) {
                return std::ranges::any_of(shape.parts, [](const Model::Part& part) { return part.bones.size() > 1; });
            });
        }
    }
    CloseImage(image);
    std::printf("%d models drawn, %d of them rooms and %d with several bones for a shape, %d that need more\n", drawn,
                rooms, several, others);
    std::fflush(stdout);
    CHECK(drawn == 1788 && rooms == 311 && several == 253 && others == 0);
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"reads", Reads},       {"damaged", Damaged},   {"commands", Writes},
        {"several", Several},   {"angles", Angles},     {"missing", Missing},   {"animates", Animates},
        {"ways_back", WaysBack}, {"turns_down", TurnsDown}, {"moves", Moves}, {"several_bones", SeveralBones},
        {"places", Places},     {"order", Order},
        {"blending", Blending}, {"sides", Sides},       {"textures", Textures},
        {"vertex_colors", VertexColors}, {"turns", Turns}, {"lights", Lights}, {"fog", Fog},
        {"turned_bones", TurnedBones}, {"depth_offsets", DepthOffsets}, {"kept_colors", KeptColors},
        {"vertex_lights", VertexLights}, {"projected", Projected},
        {"chooses", Chooses}, {"refused", Refused},
        {"make", MakeForProgram}, {"logo", Logo}, {"all", All},
    };
    return RunCase(cases, argc, argv);
}
