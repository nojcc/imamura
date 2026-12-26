// The colour of a pixel: the stages, the lighting and the fog. The expected numbers are worked out by hand from what
// the chip's settings mean. Colours are from 0 to 255 here, and 1 stands for 255 in the formulas.
#include "drawing.h"

#include <algorithm>
#include <cmath>

// 200, 100, 50, 64 as a stage's constant and 100, 200, 30, 128 at the vertices
const unsigned kConstantColor = 0x403264C8;
const Pixel kVertexColor = {100, 200, 30, 128};

const unsigned kFromConstant = 0xE;
const unsigned kFromVertices = 0x0;
const unsigned kFromBuffer = 0xD;
const unsigned kFromBefore = 0xF;

// Sources for up to three arguments, the same for the colour and the alpha
static unsigned From(unsigned a, unsigned b = 0, unsigned c = 0) {
    const unsigned sources = a | b << 4 | c << 8;
    return sources | sources << 16;
}

static Picture DrawStages(const std::function<void(CommandWriter&)>& set) {
    return Picture([&](CommandWriter& writer) {
        set(writer);
        AddDraw(writer, Cover(kVertexColor));
    });
}

static void Operations() {
    OpenDevice();
    // The constant and the vertices' colour, and the constant again as the third argument
    const auto draw = [](unsigned color, unsigned alpha, unsigned sources = From(kFromConstant, kFromVertices, kFromConstant)) {
        return DrawStages([=](CommandWriter& writer) {
            SetStage(writer, kStage0, sources, 0, color | alpha << 16, kConstantColor);
        });
    };
    CHECK(draw(0, 0).IsAll({200, 100, 50, 64}));
    CHECK(draw(1, 1).IsAll({78, 78, 6, 32}, 1));      // 200 * 100 / 255
    CHECK(draw(2, 2).IsAll({255, 255, 80, 192}, 1));  // 300 is too much
    CHECK(draw(3, 3).IsAll({172, 172, 0, 64}, 1));    // 300 - 127.5, 80 - 127.5, 192 - 127.5
    CHECK(draw(4, 4).IsAll({178, 161, 34, 112}, 1));  // 200 * 0.784 + 100 * 0.216
    CHECK(draw(5, 5).IsAll({100, 0, 20, 0}, 1));
    CHECK(draw(8, 8).IsAll({255, 178, 56, 96}, 1));   // 78 + 200, 78 + 100, 6 + 50, 32 + 64
    CHECK(draw(9, 9).IsAll({235, 118, 16, 48}, 1));   // 300 * 200 / 255, 300 * 100 / 255
    // 4 * (0.284 * -0.108 + -0.108 * 0.284 + -0.304 * -0.382) = 0.22
    CHECK(draw(6, 0).IsAll({56, 56, 56, 64}, 1));
    CHECK(draw(7, 0).IsAll({56, 56, 56, 56}, 1));
    CHECK(draw(1, 2).IsAll({78, 78, 6, 192}, 1)); // the alpha has its own operation, and its own sources
    CHECK(draw(0, 0, kFromConstant | kFromVertices << 16).IsAll({200, 100, 50, 128}));
    CloseGraphics();
}

static void Operands() {
    OpenDevice();
    const auto has = [](unsigned color, unsigned alpha, Pixel expected) {
        return DrawStages([=](CommandWriter& writer) {
                   SetStage(writer, kStage0, From(kFromConstant), color | alpha << 12, 0, kConstantColor);
               }).IsAll(expected);
    };
    CHECK(has(0, 0, {200, 100, 50, 64}));
    CHECK(has(1, 1, {55, 155, 205, 191}));
    CHECK(has(2, 2, {64, 64, 64, 200}));
    CHECK(has(3, 3, {191, 191, 191, 55}));
    CHECK(has(4, 4, {200, 200, 200, 100}));
    CHECK(has(5, 5, {55, 55, 55, 155}));
    CHECK(has(8, 6, {100, 100, 100, 50}));
    CHECK(has(9, 7, {155, 155, 155, 205}));
    CHECK(has(12, 0, {50, 50, 50, 64}));
    CHECK(has(13, 0, {205, 205, 205, 64}));
    // Each argument has its own: 200 for all three parts, minus the constant's
    CHECK(DrawStages([](CommandWriter& writer) {
              SetStage(writer, kStage0, From(kFromConstant, kFromConstant), 4 | 0 << 4 | 2 << 12 | 0 << 16, 5 | 5 << 16,
                       kConstantColor);
          }).IsAll({0, 100, 150, 136}, 1));
    CloseGraphics();
}

static void Scales() {
    OpenDevice();
    const auto has = [](unsigned scales, Pixel expected) {
        return DrawStages([=](CommandWriter& writer) {
                   SetStage(writer, kStage0, From(kFromConstant), 0, 0, 0x2832190A, scales); // 10, 25, 50, 40
               }).IsAll(expected, 1);
    };
    CHECK(has(0, {10, 25, 50, 40}));
    CHECK(has(1, {20, 50, 100, 40}));
    CHECK(has(2 | 1 << 16, {40, 100, 200, 80}));
    CHECK(has(2 << 16, {10, 25, 50, 160}));
    // A result stops at 1 before the next stage gets it: 200 * 2, then minus 200
    CHECK(DrawStages([](CommandWriter& writer) {
              SetStage(writer, kStage0, From(kFromConstant), 0, 0, kConstantColor, 1);
              SetStage(writer, kStage1, From(kFromBefore, kFromConstant), 0, 5 | 5 << 16, kConstantColor);
          }).IsAll({55, 100, 50, 0}, 1));
    CloseGraphics();
}

static void Buffer() {
    OpenDevice();
    // Each stage makes one of these. The buffer starts with the first.
    const unsigned colors[] = {0x04030201, 0x14131211, 0x24232221, 0x34333231, 0x44434241, 0x54535251};
    const Pixel start = {1, 2, 3, 4};
    // What the last stage gets from the buffer when it reads it at a place, after the changes that the bits name
    const auto has = [&](std::size_t reader, unsigned updates, Pixel expected) {
        return DrawStages([&](CommandWriter& writer) {
                   writer.Write(kStageBufferColor, colors[0]);
                   writer.Write(kStageBuffer, updates << 8);
                   for (std::size_t i = 0; i < reader; i++) {
                       SetStage(writer, kAllStages[i], From(kFromConstant), 0, 0, colors[i + 1 < 6 ? i + 1 : 5]);
                   }
                   SetStage(writer, kAllStages[reader], From(kFromBuffer));
               }).IsAll(expected);
    };
    CHECK(has(0, 0, start) && has(3, 0, start));
    // The stage right after a change still has the old colour, and the one after that the new one.
    CHECK(has(1, 0x11, start));
    CHECK(has(2, 0x11, {0x11, 0x12, 0x13, 0x14}));
    CHECK(has(5, 0x11, {0x11, 0x12, 0x13, 0x14}));
    CHECK(has(2, 0x33, {0x11, 0x12, 0x13, 0x14}));
    CHECK(has(3, 0x33, {0x21, 0x22, 0x23, 0x24}));
    CHECK(has(5, 0x88, {0x41, 0x42, 0x43, 0x44}));
    // The colour and the alpha each have a bit.
    CHECK(has(2, 0x01, {0x11, 0x12, 0x13, 4}));
    CHECK(has(2, 0x10, {1, 2, 3, 0x14}));
    // The first stage has none before it, and gets the vertices' colour.
    CHECK(DrawStages([](CommandWriter& writer) { SetStage(writer, kStage0, From(kFromBefore)); }).IsAll(kVertexColor));
    CloseGraphics();
}

// A constant whose number comes in part from the address register
static void Addresses() {
    OpenDevice();
    const auto has = [](int number, float offset, Pixel expected) {
        for (int address : {1, 2}) {
            const Picture picture = RunProgram([&](ShaderBuilder& builder) {
                SetConstant(builder, 0, address == 1 ? offset : 50, address == 2 ? offset : 50, 0, 0);
                SetConstant(builder, 9, 1, 0, 0, 1);
                SetConstant(builder, 10, 0, 1, 0, 1);
                SetConstant(builder, 12, 0, 0, 1, 1);
                SetConstant(builder, 95, 1, 1, 1, 1);
                builder.Add(kMoveAddress, Output(0, "xy"), Constant(0));
                builder.Add(kMove, Output(0), Input(0));
                builder.Add(kMove, Output(1), Constant(number, "xyzw", address));
                builder.AddFlow(kEnd);
            });
            if (!picture.IsAll(expected)) {
                return false;
            }
        }
        return true;
    };
    CHECK(has(10, 0, {0, 255, 0, 255}) && has(10, 2, {0, 0, 255, 255}) && has(10, -1, {255, 0, 0, 255}));
    CHECK(has(0, 95, {255, 255, 255, 255}));
    CHECK(has(95, 1, {0, 0, 0, 0}) && has(9, -10, {0, 0, 0, 0}) && has(10, 100000, {0, 0, 0, 0}));
    CloseGraphics();
}

struct Direction {
    float x, y, z;
};

struct Turn {
    float x, y, z, w;
};

const Turn kNoTurn = {0, 0, 0, 1};
const float kHalfRoot = 0.70710678f;
const Turn kToTheRight = {0, kHalfRoot, 0, kHalfRoot}; // 90 degrees around y: what faced the eye faces +x

// One light that every pixel sees from the same angle. Colours have red, green and blue from the highest part on.
struct Scene {
    Direction light = {0, 0, 1};
    Direction view = {0, 0, 1};
    Turn turns[3] = {kNoTurn, kNoTurn, kNoTurn}; // of the three corners
    unsigned lightKind = 1; // a direction, not a place
    unsigned kinds = 0;     // the register for all lights
    unsigned off = 0xFFFFFFFF;
    unsigned signs = 0; // tables from 0 to 1
    unsigned inputs = 0;
    unsigned scales = 0;
    unsigned highlights[2] = {0, 0};
    unsigned diffuse = 0;
    unsigned ambient = 0;
    unsigned sceneAmbient = 0;
    float distanceBias = 0;
    float distanceScale = 0;
    unsigned source = 1; // the diffuse light, or 2 for the highlights
    std::function<void(CommandWriter&)> change = [](CommandWriter&) {};
};

static unsigned Pack(unsigned red, unsigned green, unsigned blue) {
    return red << 20 | green << 10 | blue;
}

static void WriteLight(CommandWriter& writer, unsigned number, const Scene& scene) {
    const unsigned values[] = {scene.highlights[0], scene.highlights[1], scene.diffuse, scene.ambient,
                               GetFloat16(scene.light.x) | GetFloat16(scene.light.y) << 16, GetFloat16(scene.light.z),
                               0, 0, 0, scene.lightKind, GetFloat20(scene.distanceBias),
                               GetFloat20(scene.distanceScale)};
    writer.WriteFollowing(kLight0 + 0x10 * number, values, 12);
}

static Picture Light(const Scene& scene) {
    return Picture([&](CommandWriter& writer) {
        ShaderBuilder builder;
        builder.AddOutput(0, 0, 0xF);
        builder.AddOutput(1, 1, 0xF);
        builder.AddOutput(3, 2, 0x3);
        builder.AddOutput(8, 3, 0x7);
        SetConstant(builder, 0, scene.view.x, scene.view.y, scene.view.z, 0);
        builder.Add(kMove, Output(0), Input(0));
        builder.Add(kMove, Output(1), Input(1)); // the vertices' colour is the rotation here
        builder.Add(kMove, Output(2), Input(2));
        builder.Add(kMove, Output(3), Constant(0));
        builder.AddFlow(kEnd);
        LoadProgram(writer, builder);
        writer.Write(kPixelLighting, 1);
        writer.Write(kPixelLightingOff, 0);
        writer.Write(kAmbientLight, scene.sceneAmbient);
        writer.Write(kLightCount, 0);
        writer.Write(kLightOrder, 0);
        writer.Write(kLighting, scene.kinds);
        writer.Write(kLightingOff, scene.off);
        writer.Write(kLightTableSigns, scene.signs);
        writer.Write(kLightTableInputs, scene.inputs);
        writer.Write(kLightTableScales, scene.scales);
        WriteLight(writer, 0, scene);
        SetStage(writer, kStage0, From(scene.source));
        scene.change(writer);
        std::vector<Vertex> vertices = Cover();
        for (std::size_t i = 0; i < 3; i++) {
            const Turn& turn = scene.turns[i];
            const float parts[4] = {turn.x, turn.y, turn.z, turn.w};
            std::copy(parts, parts + 4, vertices[i].color);
        }
        AddDraw(writer, vertices);
    });
}

const Direction kSide = {0.6f, 0, 0.8f}; // it and the normal have a cosine of 0.8

static void Diffuse() {
    OpenDevice();
    Scene scene;
    scene.light = kSide;
    scene.sceneAmbient = Pack(10, 20, 30);
    scene.ambient = Pack(5, 6, 7);
    scene.diffuse = Pack(100, 200, 50);
    CHECK(Light(scene).IsAll({95, 186, 77, 255}, 1)); // 10 + 5 + 80, 20 + 6 + 160, 30 + 7 + 40
    // From behind only the ambient light is left, unless the light reaches both sides.
    scene.light = {0.6f, 0, -0.8f};
    CHECK(Light(scene).IsAll({15, 26, 37, 255}, 1));
    scene.lightKind |= 2;
    CHECK(Light(scene).IsAll({95, 186, 77, 255}, 1));
    // A light with a place: the surface is at (-3, 0, -4), seen from 0, and the light 3 to the right and 4 nearer.
    scene.lightKind = 0;
    scene.view = {3, 0, 4};
    scene.light = {0, 0, 0};
    CHECK(Light(scene).IsAll({95, 186, 77, 255}, 1));
    scene.light = {-3, 0, 1}; // straight in front of the surface
    CHECK(Light(scene).IsAll({115, 226, 87, 255}, 1));
    // Two more lights, which the order names, and all of it stops at 255.
    scene = {};
    scene.change = [](CommandWriter& writer) {
        Scene other;
        other.diffuse = Pack(100, 10, 200);
        WriteLight(writer, 3, other);
        other.diffuse = Pack(50, 20, 100);
        WriteLight(writer, 5, other);
        other.diffuse = Pack(100, 100, 100); // not named
        WriteLight(writer, 1, other);
        writer.Write(kLightCount, 1);
        writer.Write(kLightOrder, 3 | 5 << 4 | 1 << 8);
    };
    CHECK(Light(scene).IsAll({150, 30, 255, 255}, 1));
    CloseGraphics();
}

static void Rotations() {
    OpenDevice();
    const auto has = [](Direction light, std::initializer_list<Turn> turns, int expected) {
        Scene scene;
        scene.light = light;
        scene.diffuse = Pack(200, 200, 200);
        std::copy(turns.begin(), turns.end(), scene.turns);
        return Light(scene).IsAll({expected, expected, expected, 255}, 1);
    };
    const Turn& right = kToTheRight;
    CHECK(has({1, 0, 0}, {right, right, right}, 200) && has({0, 0, 1}, {right, right, right}, 0));
    CHECK(has({-1, 0, 0}, {right, right, right}, 0) && has(kSide, {right, right, right}, 120));
    // Around x by 90 degrees, what faced the eye faces down.
    const Turn down = {kHalfRoot, 0, 0, kHalfRoot};
    CHECK(has({0, -1, 0}, {down, down, down}, 200) && has({0, 1, 0}, {down, down, down}, 0));
    // The length makes no difference.
    CHECK(has({1, 0, 0}, {{0, 3, 0, 3}, {0, 3, 0, 3}, {0, 3, 0, 3}}, 200));
    // The same rotation with all signs changed, at any of the corners
    const Turn same = {0, -kHalfRoot, 0, -kHalfRoot};
    CHECK(has({1, 0, 0}, {same, right, right}, 200) && has({1, 0, 0}, {right, same, right}, 200));
    CHECK(has({1, 0, 0}, {right, right, same}, 200) && has({1, 0, 0}, {same, same, right}, 200));
    CloseGraphics();
}

// A table with a number at each place, and the one that the last goes to
static void WriteTable(CommandWriter& writer, int table, const std::function<float(int)>& get) {
    float values[kLightTableSize + 1];
    for (int i = 0; i <= kLightTableSize; i++) {
        values[i] = get(i);
    }
    writer.WriteLightTable(table, values);
}

static float GetRamp(int i) {
    return static_cast<float>(i) / 256; // gives back what the table is asked for
}

const unsigned kFirstTable = 1 << 16; // the bits that turn tables off
const unsigned kSecondTable = 1 << 17;
const unsigned kFresnelTable = 1 << 19;
const unsigned kReflections = 7 << 20;
const unsigned kDistanceOfFirst = 1 << 24;

static void Angles() {
    OpenDevice();
    Scene scene;
    scene.source = 2;
    scene.highlights[0] = Pack(200, 200, 200);
    scene.off = ~kFirstTable;
    scene.change = [](CommandWriter& writer) { WriteTable(writer, 0, GetRamp); };
    const auto has = [&](unsigned input, int expected) {
        scene.inputs = input;
        return Light(scene).IsAll({expected, expected, expected, 255}, 1);
    };
    // Halfway between the light and the view is (0.6, 1, 0.8) with a length of 1.414.
    scene.light = kSide;
    scene.view = {0, 2, 0};
    CHECK(has(0, 113)); // 0.8 / 1.414
    CHECK(has(1, 141)); // 1 / 1.414
    CHECK(has(2, 0));   // the surface is seen from its edge
    CHECK(has(3, 160)); // 0.8
    scene.view = kSide;
    scene.light = {0, 0, 1};
    CHECK(has(2, 160) && has(3, 200));
    // Behind the surface a table without a sign has nothing, or the same as in front for a light on both sides.
    scene.light = {0.6f, 0, -0.8f};
    CHECK(has(3, 0));
    scene.lightKind = 3;
    CHECK(has(3, 160));
    CloseGraphics();
}

static void Tables() {
    OpenDevice();
    // The size of the steps
    Scene scene;
    scene.source = 2;
    scene.off = ~kFirstTable;
    scene.highlights[0] = Pack(20, 60, 100);
    scene.change = [](CommandWriter& writer) { WriteTable(writer, 0, [](int) { return 0.5f; }); };
    const auto hasScaled = [&](unsigned scale, Pixel expected) {
        scene.scales = scale;
        return Light(scene).IsAll(expected, 1);
    };
    CHECK(hasScaled(0, {10, 30, 50, 255}) && hasScaled(1, {20, 60, 100, 255}));
    CHECK(hasScaled(2, {40, 120, 200, 255}) && hasScaled(3, {80, 240, 255, 255}));
    CHECK(hasScaled(6, {2, 8, 12, 255}) && hasScaled(7, {5, 15, 25, 255}));

    // With a sign the first half goes from 0 to 1 and the second from -1 to 0. This one has (x + 1) / 2 everywhere.
    scene = {};
    scene.source = 2;
    scene.off = ~kFirstTable;
    scene.signs = 2;
    scene.inputs = 3;
    scene.highlights[0] = Pack(200, 200, 200);
    scene.change = [](CommandWriter& writer) {
        unsigned entries[kLightTableSize];
        for (unsigned i = 0; i < 256; i++) {
            entries[i] = (i < 128 ? 2048 + 16 * i : 16 * (i - 128)) | 8 << 12;
        }
        writer.Write(kLightTableIndex, 0);
        writer.WriteRepeated(kLightTable, entries, kLightTableSize);
    };
    const auto hasSigned = [&](Direction light, int expected) {
        scene.light = light;
        return Light(scene).IsAll({expected, expected, expected, 255}, 1);
    };
    CHECK(hasSigned(kSide, 180) && hasSigned({0.6f, 0, -0.8f}, 20)); // 0.9 and 0.1
    CHECK(hasSigned({0, 0, 1}, 200) && hasSigned({0, 0, -1}, 0) && hasSigned({1, 0, 0}, 100));
    scene.lightKind = 3; // the sign counts for a light on both sides too
    CHECK(hasSigned({0.6f, 0, -0.8f}, 20));
    CloseGraphics();
}

static void Distances() {
    OpenDevice();
    Scene scene;
    scene.lightKind = 0;
    scene.view = {0, 0, 1};
    scene.light = {0, 0, 2}; // 3 away from the surface, which is at (0, 0, -1)
    scene.diffuse = Pack(200, 100, 0);
    scene.ambient = Pack(0, 40, 80);
    scene.sceneAmbient = Pack(10, 10, 10);
    scene.off = ~kDistanceOfFirst;
    scene.change = [](CommandWriter& writer) { WriteTable(writer, 16, GetRamp); };
    const auto has = [&](float bias, float scale, Pixel expected) {
        scene.distanceBias = bias;
        scene.distanceScale = scale;
        return Light(scene).IsAll(expected, 1);
    };
    CHECK(has(-0.5f, 0.25f, {60, 45, 30, 255})); // a quarter, but all of the scene's own light
    CHECK(has(0.5f, 0, {110, 80, 50, 255}));
    CHECK(has(0, 1, {210, 150, 90, 255}) && has(-4, 1, {10, 10, 10, 255})); // stops at 1 and at 0
    // Halfway between two places of the table, one with 0 and one with 1
    scene.change = [](CommandWriter& writer) { WriteTable(writer, 16, [](int i) { return i > 64 ? 1.f : 0.f; }); };
    CHECK(has(64.5f / 256, 0, {110, 80, 50, 255}));
    CHECK(has(64.25f / 256, 0, {60, 45, 30, 255}));
    CHECK(has(64.f / 256, 0, {10, 10, 10, 255}));
    // and one that falls
    scene.change = [](CommandWriter& writer) { WriteTable(writer, 16, [](int i) { return i > 64 ? 0.f : 1.f; }); };
    CHECK(has(64.25f / 256, 0, {160, 115, 70, 255}));
    // Each light has its own table.
    scene.change = [&](CommandWriter& writer) {
        WriteTable(writer, 18, [](int) { return 0.5f; });
        WriteLight(writer, 2, scene);
        writer.Write(kLightOrder, 2);
        writer.Write(kLightingOff, ~(4u << 24));
    };
    CHECK(has(0, 0, {110, 80, 50, 255}));
    // Highlights get weaker in the same way.
    scene.source = 2;
    scene.highlights[0] = Pack(100, 60, 20);
    CHECK(has(0, 0, {50, 30, 10, 255}));
    CloseGraphics();
}

static void Highlights() {
    OpenDevice();
    // Each table has the same number everywhere.
    const auto fill = [](CommandWriter& writer) {
        const float values[] = {0.25f, 0.5f, 0, 0.5f, 1, 0.25f, 0.5f}; // 4 to 6 are blue, green and red
        for (int table : {0, 1, 3, 4, 5, 6}) {
            WriteTable(writer, table, [&](int) { return values[table]; });
        }
    };
    Scene scene;
    scene.source = 2;
    scene.highlights[0] = Pack(40, 80, 120);
    scene.highlights[1] = Pack(200, 100, 50);
    scene.change = fill;
    const auto has = [&](unsigned kind, unsigned on, Pixel expected) {
        scene.kinds = kind << 4;
        scene.off = ~on;
        return Light(scene).IsAll(expected, 1);
    };
    // 40 / 4 + 200 / 2 / 2, 80 / 4 + 100 / 2 / 4, 120 / 4 + 50 / 2
    CHECK(has(4, kFirstTable | kSecondTable | kReflections, {60, 32, 55, 255}));
    CHECK(has(4, kFirstTable | kSecondTable, {110, 70, 55, 255})); // a table that is off changes nothing
    CHECK(has(4, 0, {240, 180, 170, 255}));
    CHECK(has(2, kFirstTable | kSecondTable | kReflections, {60, 70, 55, 255})); // this kind has red alone
    CHECK(has(3, kFirstTable | kSecondTable | kReflections, {110, 70, 55, 255})); // and this one none

    // The light is at the side, so that the surface faces it by 0.8.
    scene.light = kSide;
    scene.lightKind = 1 | 1 << 2;
    CHECK(has(4, kFirstTable | kSecondTable, {108, 66, 49, 255})); // 10, 20 and 30 have become 8, 16 and 24
    scene.lightKind = 1 | 1 << 3;
    CHECK(has(4, kFirstTable | kSecondTable, {90, 60, 50, 255})); // 100, 50 and 25 have become 80, 40 and 20
    // From behind they are there, unless the material says no, or the light reaches both sides.
    scene.light = {0, 0, -1};
    scene.lightKind = 1;
    CHECK(has(4, kFirstTable | kSecondTable, {110, 70, 55, 255}));
    CHECK(has(4 | 1 << 23, kFirstTable | kSecondTable, {0, 0, 0, 255}));
    scene.lightKind = 3;
    CHECK(has(4 | 1 << 23, kFirstTable | kSecondTable, {110, 70, 55, 255}));
    CloseGraphics();
}

static void Fresnel() {
    OpenDevice();
    Scene scene;
    scene.view = kSide;
    scene.inputs = 2 << 12;
    scene.diffuse = Pack(100, 100, 100);
    scene.highlights[0] = Pack(50, 50, 50);
    scene.off = ~kFresnelTable;
    scene.change = [](CommandWriter& writer) { WriteTable(writer, 3, GetRamp); };
    const auto has = [&](unsigned source, unsigned kinds, int alpha) {
        scene.source = source;
        scene.kinds = kinds;
        const int color = source == 1 ? 100 : 50;
        return Light(scene).IsAll({color, color, color, alpha}, 1);
    };
    const unsigned kind = 1 << 4; // has the table, and no highlights
    CHECK(has(1, kind, 255) && has(1, kind | 1 << 2, 204) && has(1, kind | 1 << 3, 255)); // 0.8
    CHECK(has(2, kind, 255) && has(2, kind | 1 << 2, 255) && has(2, kind | 1 << 3, 204));
    CHECK(has(1, kind | 3 << 2, 204) && has(2, kind | 3 << 2, 204));
    CHECK(has(1, 3 << 2, 255)); // kind 0 does not have it
    CloseGraphics();
}

static void BumpMaps() {
    OpenDevice();
    // A picture of one colour as the second texture, with the alpha in the lowest byte. A half is 0 and 0xE6 is 0.8.
    const auto has = [](unsigned color, unsigned kinds, Direction light, Turn turn, int expected) {
        Scene scene;
        scene.light = light;
        scene.turns[0] = scene.turns[1] = scene.turns[2] = turn;
        scene.diffuse = Pack(200, 200, 200);
        scene.kinds = 1 << 22 | 1 << 28 | kinds;
        scene.change = [=](CommandWriter& writer) {
            CHECK(FillGraphicsMemory(kImage, kImage + 8 * 8 * 4, color, 4));
            const unsigned values[] = {0, 8 << 16 | 8, 0, 0, kImage / 8};
            writer.WriteFollowing(kTexture1, values, 5);
            writer.Write(kTexture1Format, 0);
            writer.Write(kTexturesOn, 2);
        };
        return Light(scene).IsAll({expected, expected, expected, 255}, 2);
    };
    const unsigned readsDepth = 1 << 30;
    CHECK(has(0xFF8080FF, 0, {1, 0, 0}, kNoTurn, 200) && has(0x80FF80FF, 0, {0, 1, 0}, kNoTurn, 200));
    CHECK(has(0x808000FF, 0, {0, 0, 1}, kNoTurn, 200));
    // (0.6, 0, 0.8), whose last part follows from the others or is in the texture
    CHECK(has(0xCC8000FF, 0, {0, 0, 1}, kNoTurn, 160) && has(0xCC8000FF, 0, {1, 0, 0}, kNoTurn, 120));
    CHECK(has(0xCC80E6FF, readsDepth, {0, 0, 1}, kNoTurn, 160));
    CHECK(has(0xCC801AFF, readsDepth, {0, 0, -1}, kNoTurn, 160));
    CHECK(has(0xFF8080FF, readsDepth, {0, 0, 1}, kNoTurn, 0));
    // The rotation makes it (0.8, 0, -0.6).
    CHECK(has(0xCC8000FF, 0, {1, 0, 0}, kToTheRight, 160) && has(0xCC8000FF, 0, {0, 0, -1}, kToTheRight, 120));
    CloseGraphics();
}

static void Fog() {
    OpenDevice();
    // A quarter is left at half the depth, and three quarters one place further. The ends have 1 and 0.
    const auto has = [](float z, unsigned mode, Pixel expected) {
        return Picture([=](CommandWriter& writer) {
                   float left[kFogTableSize + 1];
                   std::fill(std::begin(left), std::end(left), 0.f);
                   left[0] = 1;
                   left[64] = 0.25f;
                   left[65] = 0.75f;
                   left[128] = 0.5f;
                   writer.Write(kFogColor, 20 | 100 << 8 | 255 << 16);
                   writer.WriteFogTable(left);
                   writer.Write(kStageBuffer, mode);
                   AddDraw(writer, Cover({200, 0, 55, 128}, z));
               }).IsAll(expected, 1);
    };
    CHECK(has(-0.5f, 0, {200, 0, 55, 128}));
    CHECK(has(-0.5f, 5, {65, 75, 205, 128})); // 50 + 15, 0 + 75, 14 + 191
    CHECK(has(-64.5f / 128, 5, {110, 50, 155, 128}));
    CHECK(has(-65.5f / 128, 5, {88, 62, 180, 128})); // back to 0 from 0.75: 75 + 12.5, 62.5, 21 + 159
    CHECK(has(-0.25f, 5, {20, 100, 255, 128}));
    CHECK(has(0, 5, {200, 0, 55, 128}));
    CHECK(has(-1, 5, {110, 50, 155, 128})); // the end of the last place
    CloseGraphics();
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"operations", Operations}, {"operands", Operands},     {"scales", Scales},
                              {"buffer", Buffer},         {"addresses", Addresses},   {"diffuse", Diffuse},
                              {"rotations", Rotations},   {"angles", Angles},         {"tables", Tables},
                              {"distances", Distances},   {"highlights", Highlights}, {"fresnel", Fresnel},
                              {"bump_maps", BumpMaps},    {"fog", Fog}};
    return RunCase(cases, argc, argv);
}
