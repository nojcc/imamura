// Reads models made here, checks the commands written for them, and draws them. Only drawing needs a graphics card.
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <string>

#include <SDL3/SDL.h>

#include "assets/archive.h"
#include "assets/bytes.h"
#include "assets/compression.h"
#include "assets/model.h"
#include "assets/version.h"
#include "device.h"
#include "imamura/image.h"
#include "imamura/video.h"
#include "model_builder.h"
#include "models/commands.h"
#include "models/viewer.h"

using namespace Imamura;
using Assets::Model;
namespace fs = std::filesystem;

// A model with a bit of everything that is read
static ModelBuilder MakeFull() {
    ModelBuilder builder;
    builder.bones = {{}, {0, 2, 1, 2, 3}, {1, 0.5f, 4, 0, 0}};
    builder.textures = {{"first", 0x6757, 0x1401, 8, 8, 1, std::string(64, '\x40')},
                        {"second", 0x6752, 0x1401, 16, 8, 1, std::string(512, '\x70')}};
    MadeMaterial plain;
    plain.diffuse = 0x40302010;
    MadeMaterial full;
    full.textures = {{1, 1, {2, 3}, {0.5f, 0.25f}, 1, 0x2601}, {0, 3}};
    full.stages = {{0x2100, {0x84C0, 0x84C1, 0x8576}, 0x104, {0x8576, 0x84C0, 0x8577}, 0x8579, 2},
                   {0x1E01, {0x8578, 0x8577, 0x8577}}};
    full.constants[2] = 0x04030201;
    full.sides = 3;
    full.isBlended = true;
    full.isDepthWritten = true;
    builder.materials = {plain, full};
    MadeShape colored = MakeRectangle(-1, -1, 1, 1, 0, 2);
    colored.hasColors = true;
    colored.hasWideIndices = true;
    builder.shapes = {MakeRectangle(-2, -2, 2, 2), colored};
    builder.meshes = {{1, 1}, {0, 0}};
    return builder;
}

static void Reads() {
    const std::string data = MakeFull().Build();
    Model model;
    CHECK(Assets::ReadModel(data, model) == "");
    CHECK(model.name == "title_logo" && model.bones.size() == 3 && model.textures.size() == 2);
    CHECK(model.bones[2].parent == 1 && model.bones[1].scale[1] == 2 && model.bones[1].translation[2] == 3);

    CHECK(model.materials.size() == 2);
    const Model::Material& material = model.materials[1];
    CHECK(material.culling == 0 && model.materials[0].culling == 2);
    CHECK(material.textures.size() == 2 && material.textures[0].texture == 1 && material.textures[0].smallFilter == 3);
    CHECK(material.textures[0].largeFilter == 1 && material.textures[0].wrapX == 2);
    CHECK(material.coordinates[0].kind == 1 && material.coordinates[1].kind == 3);
    CHECK(material.coordinates[0].scale[1] == 3 && material.coordinates[0].translation[0] == 0.5f);
    CHECK(material.coordinates[0].rotation == 1);
    CHECK(material.stages.size() == 2 && material.stages[0].operations == (1 | 2 << 16));
    CHECK(material.stages[0].sources == (3 | 4 << 4 | 14 << 8 | 14 << 16 | 3 << 20 | 0 << 24));
    CHECK(material.stages[0].constant == 2 && material.constants[2] == 0x04030201);
    CHECK(material.isBlended && material.blending == (6u << 16 | 7u << 20 | 1u << 24));
    CHECK(material.isDepthTested && material.isDepthWritten && material.depthFunction == 4);
    CHECK(std::abs(model.materials[0].diffuse[1] - 32 / 255.f) < 1e-6f);

    CHECK(model.shapes.size() == 2 && model.meshes.size() == 2 && model.meshes[0].shape == 1);
    const Model::Shape& shape = model.shapes[1];
    CHECK(shape.parts.size() == 1 && shape.parts[0].bones == std::vector{2} && shape.parts[0].vertexCount == 4);
    CHECK(shape.parts[0].hasWideIndices && !model.shapes[0].parts[0].hasWideIndices);
    CHECK(shape.attributes[Model::kColor].isPresent && !model.shapes[0].attributes[Model::kColor].isPresent);
    CHECK(shape.attributes[Model::kNormal].isConstant && shape.attributes[Model::kNormal].constant[2] == 1);
    CHECK(shape.attributes[Model::kCoordinates0].type == 2 && shape.attributes[Model::kCoordinates0].count == 2);
}

// Whatever is wrong with a file, reading it ends, and what it gives can be used.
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
            CHECK(Models::WriteModel(writer, model, kMainMemory + 0x100000, shaders, {{}, 1, 1, 2}));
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
}

// Goes through a list and keeps what each register was last set to.
static std::map<unsigned, unsigned> ReadCommands(const unsigned* words, unsigned size) {
    std::map<unsigned, unsigned> registers;
    for (unsigned i = 0; i + 1 < size / 4;) {
        const unsigned header = words[i + 1];
        const unsigned more = header >> 20 & 0x7FF;
        unsigned mask = 0;
        for (int byte = 0; byte < 4; byte++) {
            mask |= header >> (16 + byte) & 1 ? 0xFFu << (8 * byte) : 0;
        }
        for (unsigned j = 0; j <= more; j++) {
            unsigned& value = registers[(header & 0xFFFF) + (header >> 31 ? j : 0)];
            value = (value & ~mask) | (words[j == 0 ? i : i + 1 + j] & mask);
        }
        i += (2 + more + 1) / 2 * 2;
    }
    return registers;
}

// The registers for a material and a shape have what the game's functions would put there.
static void Commands() {
    ModelBuilder builder = MakeFull();
    builder.meshes = {{1, 1}};
    const std::string data = builder.Build();
    Model model;
    CHECK(Assets::ReadModel(data, model) == "" && Models::GetMissing(model) == "");
    const unsigned address = kMainMemory + 0x100000;
    const std::string shaders = BuildModelShader();
    CommandWriter writer(kMainMemory, 0x40000);
    CHECK(Models::WriteModel(writer, model, address, shaders, {{}, 1, 1, 2}));
    const unsigned size = writer.Finish();
    CHECK(size != 0);
    auto registers = ReadCommands(static_cast<unsigned*>(GetGraphicsMemory(kMainMemory, size)), size);
    CHECK(registers[kCulling] == 0 && registers[kDepthTest] == (1 | 4 << 4 | 0xF00 | 1 << 12));
    CHECK(registers[kColorOperation] == 0x00E40100 && registers[kBlending] == 0x01760000);
    CHECK(registers[kColorRead] == 0xF && registers[kDepthRead] == 2 && registers[kDepthWrite] == 2);
    CHECK(registers[kTexturesOn] == 0x11003 && registers[kTexture0 + 1] == (16 << 16 | 8));
    CHECK(registers[kTexture0 + 2] == (1 << 1 | 1 << 2 | 2 << 8 | 2 << 12) && registers[kTexture0Format] == 0);
    CHECK(registers[kTexture0 + 4] == (address + model.textures[1].offset) / 8);
    CHECK(registers[kTexture1 + 4] == (address + model.textures[0].offset) / 8 && registers[kTexture1Format] == 7);
    CHECK(registers[kStage0] == model.materials[1].stages[0].sources && registers[kStage0 + 3] == 0x04030201);
    CHECK(registers[kStage2] == 0x0FFF0FFF && registers[kStage5 + 3] == 0xFFFFFFFF);
    CHECK(registers[kPixelLighting] == 0 && registers[kPixelLightingOff] == 1);
    // The switches: textures, colours and the first coordinates
    CHECK((registers[kSwitches] & 0xFFFF) == (1 << 1 | 1 << 5 | 1 << 6));
    CHECK(registers[kVertexBase + 1] == (0xB | 0xD << 12 | 0x6 << 16));
    CHECK(registers[kVertexBase + 2] == (0x1E6u << 16 | 8u << 28));
    CHECK(registers[kIndices] == ((0x100000 + model.shapes[1].parts[0].indexOffset) | 1u << 31));
    CHECK(registers[kVertexCount] == 6 && registers[kGeometryStage] == 0x100);

    // Without enough room there is no list, and without a program nothing is written.
    CommandWriter small(kMainMemory, 0x100);
    CHECK(Models::WriteModel(small, model, address, shaders, {{}, 1, 1, 2}) && small.Finish() == 0);
    CommandWriter other(kMainMemory, 0x40000);
    CHECK(!Models::WriteModel(other, model, address, "no program", {{}, 1, 1, 2}));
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
    check([](ModelBuilder& builder) { builder.materials[0].hasFog = true; }, "fog");
    check([](ModelBuilder& builder) { builder.materials[0].hasVertexLighting = true; }, "lighting at the vertices");
    check([](ModelBuilder& builder) { builder.materials[0].stages[0].buffer = 0x8578; },
          "colour stages that keep a colour for later ones");
    check([](ModelBuilder& builder) { builder.materials[0].hasDepthOffset = true; }, "an offset to the depth");
    check([](ModelBuilder& builder) { builder.materials[0].textures[0].kind = 4; },
          "texture coordinates made from the position");
    check([](ModelBuilder& builder) { builder.shapes[0].skinning = 2; }, "shapes that move with several bones");
    check([](ModelBuilder& builder) { builder.bones[0].rotation = 1; }, "bones that are turned");
    // A material that nothing is drawn with does not matter.
    check([](ModelBuilder& builder) {
        builder.materials.push_back({});
        builder.materials[1].hasFog = true;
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
    CHECK(viewer.Load(MakeFolder("refused", other) / "romfs") == "actors/zelda2_mag.gar.lzs has no model of the logo");
    other = builder;
    other.materials[0].hasFog = true;
    CHECK(viewer.Load(MakeFolder("refused", other) / "romfs") ==
          "the model needs fog, which this program does not have");
    // Lighting that no stage uses does not matter. A stage that does is left to the library to name.
    other = builder;
    other.materials[0].stages[0].sources[0] = 0x6210;
    CHECK(viewer.Load(MakeFolder("refused", other) / "romfs") == "the model can't be drawn");
}

// The logo in the player's own copy, which IMAMURA_IMAGE names. Prints counts only.
static void Logo() {
    const char* path = std::getenv("IMAMURA_IMAGE");
    if (!path || !*path) {
        Skip("IMAMURA_IMAGE is not set");
    }
    OpenDevice();
    const char* error = nullptr;
    Image* image = OpenImage(path, &error);
    CHECK(image && Assets::CheckVersion(image, Assets::kUsa11) == "");
    const fs::path folder = "local_test_logo";
    for (int i = 0; i < GetImageFileCount(image); i++) {
        const std::string name = GetImageFilePath(image, i);
        if (name != "/actors/zelda2_mag.gar.lzs" && name != "/shaders/GzwShader.shbin") {
            continue;
        }
        std::string data(GetImageFileSize(image, i), '\0'), unpacked;
        CHECK(ReadImageFile(image, i, 0, data.data(), data.size()));
        if (Assets::IsPacked(data)) {
            CHECK(Assets::Unpack(data, unpacked) == "");
            data.swap(unpacked);
        }
        WriteFile(folder / name.substr(1), data);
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

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"reads", Reads},       {"damaged", Damaged},   {"commands", Commands},
        {"missing", Missing},   {"places", Places},     {"order", Order},
        {"blending", Blending}, {"sides", Sides},       {"textures", Textures},
        {"vertex_colors", VertexColors}, {"turns", Turns}, {"refused", Refused},
        {"make", MakeForProgram}, {"logo", Logo},
    };
    return RunCase(cases, argc, argv);
}
