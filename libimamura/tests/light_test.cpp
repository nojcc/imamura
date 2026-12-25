// Draws with the lighting of each pixel and with fog, and compares pixels with values worked out by hand.
#include "drawing.h"

#include <array>
#include <cmath>

#include "imamura/texture.h"

struct Color {
    int red, green, blue;
};

struct Direction {
    float x, y, z;
};

const Color kBlack = {0, 0, 0};
const Direction kFront = {0, 0, 1}; // where an unturned surface faces
const float kHalfRoot = 0.70710678f;

enum Kind { kDirectional = 1, kTwoSided = 2, kNarrowsFirst = 4, kNarrowsSecond = 8 };

// The bits that turn a table on when they are 0
enum Off : unsigned { kFirstOff = 1 << 16, kSecondOff = 1 << 17, kFresnelOff = 1 << 19, kReflectOff = 7 << 20 };
const unsigned kAllOff = 0xFFFFFFFF;

struct Light {
    Color first = kBlack; // the two highlights
    Color second = kBlack;
    Color diffuse = kBlack;
    Color ambient = kBlack;
    Direction place = kFront;
    Direction spot = kFront;
    unsigned kind = kDirectional;
    float distanceBias = 0;
    float distanceScale = 0;
};

static unsigned Pack(Color color) {
    return static_cast<unsigned>(color.red << 20 | color.green << 10 | color.blue);
}

static void SetLight(CommandWriter& writer, unsigned number, const Light& light) {
    const auto whole = [](float value) { return static_cast<unsigned>(std::lround(value * 2047)) & 0x1FFF; };
    const unsigned values[] = {Pack(light.first), Pack(light.second), Pack(light.diffuse), Pack(light.ambient),
                               GetFloat16(light.place.x) | GetFloat16(light.place.y) << 16, GetFloat16(light.place.z),
                               whole(light.spot.x) | whole(light.spot.y) << 16, whole(light.spot.z), 0, light.kind,
                               GetFloat20(light.distanceBias), GetFloat20(light.distanceScale)};
    writer.WriteFollowing(kLight0 + 0x10 * number, values, 12);
}

// Turns the lighting on, with the lights of the order from its lowest digit on. The result of a pixel is a source of the
// stages: 1 for the diffuse light, 2 for the highlights.
static void SetLighting(CommandWriter& writer, unsigned source, unsigned kinds = 0, unsigned off = kAllOff,
                        unsigned order = 0, unsigned count = 1, Color ambient = kBlack) {
    writer.Write(kPixelLighting, 1);
    writer.Write(kPixelLightingOff, 0);
    writer.Write(kAmbientLight, Pack(ambient));
    writer.Write(kLightCount, count - 1);
    writer.Write(kLighting, kinds);
    writer.Write(kLightingOff, off);
    writer.Write(kLightTableSigns, 0);
    writer.Write(kLightTableInputs, 0);
    writer.Write(kLightTableScales, 0);
    writer.Write(kLightOrder, order);
    SetStage(writer, kStage0, source | source << 16);
}

typedef std::array<float, 4> Rotation;
const Rotation kUnturned = {0, 0, 0, 1};
const Rotation kRight = {0, kHalfRoot, 0, kHalfRoot}; // turns the front to the right

static Rotation Opposite(Rotation rotation) {
    for (float& part : rotation) {
        part = -part;
    }
    return rotation;
}

// Draws a triangle over the whole picture with a rotation for each corner. The way to the viewer is the same everywhere,
// or the opposite of the position.
struct Surface {
    std::array<Rotation, 3> rotations = {kUnturned, kUnturned, kUnturned};
    Direction view = kFront;
    bool hasPlaces = false;
};

static void AddSurface(CommandWriter& writer, const Surface& surface = {}, unsigned address = kVertices) {
    ShaderBuilder builder;
    builder.AddOutput(0, 0, 0xF);
    builder.AddOutput(1, 1, 0xF);
    builder.AddOutput(8, 2, 0x7);
    builder.AddOutput(3, 3, 0x3);
    SetConstant(builder, 0, surface.view.x, surface.view.y, surface.view.z, 1);
    builder.Add(kMove, Output(0), Input(0));
    builder.Add(kMove, Output(1), Input(1));
    builder.Add(kMove, Output(2), surface.hasPlaces ? -Input(0) : Constant(0));
    builder.Add(kMove, Output(3), Input(2));
    builder.AddFlow(kEnd);
    LoadProgram(writer, builder);
    std::vector<Vertex> vertices = Cover();
    for (std::size_t i = 0; i < 3; i++) {
        std::copy(surface.rotations[i].begin(), surface.rotations[i].end(), vertices[i].color);
    }
    AddDraw(writer, vertices, address);
}

static Pixel WithAlpha(Color color, int alpha = 255) {
    return {color.red, color.green, color.blue, alpha};
}

// One light on a surface that has the same light everywhere
static bool Shines(const Light& light, Color expected, const Surface& surface = {}) {
    return Picture([&](CommandWriter& writer) {
               SetLighting(writer, 1);
               SetLight(writer, 0, light);
               AddSurface(writer, surface);
           }).IsAll(WithAlpha(expected), 1);
}

static void Diffuse() {
    OpenDevice();
    Light light;
    light.diffuse = {200, 100, 40};
    light.ambient = {10, 20, 30};
    CHECK(Shines(light, {210, 120, 70}));
    light.place = {0, 0, 5}; // only the direction counts
    CHECK(Shines(light, {210, 120, 70}));
    light.place = {0.8660254f, 0, 0.5f};
    CHECK(Shines(light, {110, 70, 50}));
    light.place = {0, 0, -1}; // from behind
    CHECK(Shines(light, {10, 20, 30}));
    light.kind |= kTwoSided;
    CHECK(Shines(light, {210, 120, 70}));

    // Several lights in an order of their own. Number 0 is not in it.
    const Picture several([](CommandWriter& writer) {
        SetLighting(writer, 1, 0, kAllOff, 0x25, 2, {5, 6, 7});
        Light one;
        one.diffuse = {255, 255, 255};
        SetLight(writer, 0, one);
        one.diffuse = {100, 0, 200};
        SetLight(writer, 5, one);
        one.diffuse = {0, 50, 100};
        SetLight(writer, 2, one);
        AddSurface(writer);
    });
    CHECK(several.IsAll({105, 56, 255, 255}, 1)); // no more than 255

    // Without lights the stages get nothing from them.
    const Picture off([&](CommandWriter& writer) {
        SetLighting(writer, 1);
        SetLight(writer, 0, light);
        writer.Write(kPixelLighting, 0);
        writer.Write(kPixelLightingOff, 1);
        AddSurface(writer);
    });
    CHECK(off.IsAll({0, 0, 0, 0}));
    CloseGraphics();
}

static void Rotations() {
    OpenDevice();
    Light light;
    light.diffuse = {200, 200, 200};
    light.place = {1, 0, 0};
    const Color full = {200, 200, 200};
    CHECK(Shines(light, kBlack));
    CHECK(Shines(light, full, {{kRight, kRight, kRight}}));
    const Rotation longer = {0, 3, 0, 3};
    CHECK(Shines(light, full, {{longer, longer, longer}}));
    // The opposite rotation is the same one, whichever corners have it.
    const Rotation opposite = Opposite(kRight);
    CHECK(Shines(light, full, {{kRight, opposite, kRight}}));
    CHECK(Shines(light, full, {{opposite, kRight, kRight}}));
    CHECK(Shines(light, full, {{kRight, opposite, opposite}}));

    // Between two rotations it goes the shorter way, and it does not matter which of two opposites a corner has.
    const auto draw = [&](Rotation second, Rotation third) {
        return Picture([&](CommandWriter& writer) {
            SetLighting(writer, 1);
            SetLight(writer, 0, light);
            AddSurface(writer, {{kUnturned, second, third}});
        });
    };
    const Picture plain = draw(kRight, kUnturned);
    const Picture turned = draw(opposite, Opposite(kUnturned));
    for (int x = 0; x < kSize; x++) {
        // The second corner is two pictures to the right of the first one.
        const float share = (static_cast<float>(x) + 0.5f) / (2 * kSize);
        const float angle = 2 * std::atan2(share * kHalfRoot, 1 - share + share * kHalfRoot);
        const int value = static_cast<int>(std::lround(200 * std::sin(angle)));
        CHECK(plain.Has(x, 3, {value, value, value, 255}, 1));
        CHECK(turned.Has(x, 3, {value, value, value, 255}, 1));
    }

    // A corner is compared with the first one of its own triangle, and not with one of the draw before. That one is
    // turned so that the two rotations here would seem opposites next to it.
    const auto turn = [](float half) { return Rotation{0, std::sin(half), 0, std::cos(half)}; };
    const float third = 1.0471976f; // of half a turn
    const Picture after([&](CommandWriter& writer) {
        SetLighting(writer, 1);
        SetLight(writer, 0, light);
        const Rotation before = turn(third * 2.25f);
        AddSurface(writer, {{before, before, before}}, kVertices + 0x1000);
        AddSurface(writer, {{turn(third / 2), turn(third), turn(third / 2)}});
    });
    for (int x = 0; x < kSize; x++) {
        const float share = (static_cast<float>(x) + 0.5f) / (2 * kSize);
        const float half = std::atan2((1 - share) * std::sin(third / 2) + share * std::sin(third),
                                      (1 - share) * std::cos(third / 2) + share * std::cos(third));
        const int value = static_cast<int>(std::lround(200 * std::sin(2 * half)));
        CHECK(after.Has(x, 3, {value, value, value, 255}, 1));
    }
    CloseGraphics();
}

typedef float LightValues[kLightTableSize + 1];

// A table that gives what it is asked for
static void WriteStraightTable(CommandWriter& writer, int table) {
    LightValues values;
    for (int i = 0; i <= kLightTableSize; i++) {
        values[i] = static_cast<float>(i) / kLightTableSize;
    }
    writer.WriteLightTable(table, values);
}

// One value for the first half, which has the numbers from 0 on, and one for the second, which has those below 0 when
// a table has both
static void WriteHalves(CommandWriter& writer, int table, float first, float second) {
    LightValues values;
    for (int i = 0; i <= kLightTableSize; i++) {
        values[i] = i < kLightTableSize / 2 ? first : second;
    }
    writer.WriteLightTable(table, values);
}

// The highlights of one light
static Picture Highlight(const Light& light, unsigned kinds, unsigned off,
                         const std::function<void(CommandWriter&)>& change, const Surface& surface = {}) {
    return Picture([&](CommandWriter& writer) {
        SetLighting(writer, 2, kinds, off);
        SetLight(writer, 0, light);
        change(writer);
        AddSurface(writer, surface);
    });
}

const auto kNoChange = [](CommandWriter&) {};

static void Highlights() {
    OpenDevice();
    Light light;
    light.first = {200, 100, 0};
    light.second = {0, 40, 80};
    CHECK(Highlight(light, 0, kAllOff, kNoChange).IsAll({200, 140, 80, 255}, 1)); // whatever the angle is

    // The first table, with each of its inputs. The light is 60 degrees to the right, the viewer 60 to the left.
    light.second = kBlack;
    light.place = {0.8660254f, 0, 0.5f};
    Surface surface = {.view = {-0.8660254f, 0, 0.5f}};
    const auto withInput = [&](unsigned input, unsigned scale = 0) {
        return Highlight(light, 0, kAllOff & ~kFirstOff, [=](CommandWriter& writer) {
            WriteStraightTable(writer, 0);
            writer.Write(kLightTableInputs, input);
            writer.Write(kLightTableScales, scale);
        }, surface);
    };
    CHECK(withInput(0).IsAll({200, 100, 0, 255}, 1)); // half way between the two is the front
    CHECK(withInput(1).IsAll({100, 50, 0, 255}, 1));
    CHECK(withInput(2).IsAll({100, 50, 0, 255}, 1));
    CHECK(withInput(3).IsAll({100, 50, 0, 255}, 1));
    CHECK(withInput(3, 1).IsAll({200, 100, 0, 255}, 1)); // times 2, 4, a quarter and a half
    CHECK(withInput(3, 2).IsAll({255, 200, 0, 255}, 1));
    CHECK(withInput(3, 6).IsAll({25, 13, 0, 255}, 1));
    CHECK(withInput(3, 7).IsAll({50, 25, 0, 255}, 1));
    surface.view = {-2.5980762f, 0, 1.5f}; // how far away the viewer is does not count
    CHECK(withInput(0).IsAll({200, 100, 0, 255}, 1));

    // Between two entries it goes in a straight line.
    light.place = {3, 0, 4}; // 0.8 is entry 204.8
    const auto between = Highlight(light, 0, kAllOff & ~kFirstOff, [](CommandWriter& writer) {
        LightValues values = {};
        values[204] = 0.25f;
        values[205] = 0.75f;
        writer.WriteLightTable(0, values);
        writer.Write(kLightTableInputs, 3);
    });
    CHECK(between.IsAll({130, 65, 0, 255}, 1));
    CloseGraphics();
}

static void TableSides() {
    OpenDevice();
    Light light;
    light.first = {200, 200, 200};
    const auto draw = [&](float z, unsigned signs) {
        light.place = {4, 0, z}; // 0.6 or its opposite
        return Highlight(light, 0, kAllOff & ~kFirstOff, [=](CommandWriter& writer) {
            WriteHalves(writer, 0, 0.25f, 0.75f);
            writer.Write(kLightTableSigns, signs);
            writer.Write(kLightTableInputs, 3);
        });
    };
    const Pixel low = {50, 50, 50, 255};
    const Pixel high = {150, 150, 150, 255};
    CHECK(draw(3, 0).IsAll(high, 1));
    CHECK(draw(-3, 0).IsAll(low, 1)); // as if it were 0
    CHECK(draw(3, 1 << 1).IsAll(low, 1));
    CHECK(draw(-3, 1 << 1).IsAll(high, 1));
    light.kind |= kTwoSided;
    CHECK(draw(-3, 0).IsAll(high, 1)); // the sign does not count
    CloseGraphics();
}

static void SecondHighlight() {
    OpenDevice();
    Light light;
    light.second = {200, 100, 80};
    const auto draw = [&](unsigned kind, unsigned off) {
        return Highlight(light, kind << 4, off, [](CommandWriter& writer) {
            WriteHalves(writer, 0, 0.125f, 0.125f);
            WriteHalves(writer, 1, 0.5f, 0.5f);
            WriteHalves(writer, 6, 0.75f, 0.75f); // red
            WriteHalves(writer, 5, 0.25f, 0.25f); // green
            WriteHalves(writer, 4, 0, 0);         // blue
        });
    };
    CHECK(draw(4, kAllOff & ~kSecondOff).IsAll({100, 50, 40, 255}, 1));
    CHECK(draw(0, kAllOff & ~kSecondOff).IsAll({200, 100, 80, 255}, 1)); // this kind does not have the table
    light.first = {40, 0, 200}; // with a table of its own
    CHECK(draw(4, kAllOff & ~kFirstOff & ~kSecondOff).IsAll({105, 50, 65, 255}, 1));
    light.first = kBlack;
    CHECK(draw(4, kAllOff & ~kReflectOff).IsAll({150, 25, 0, 255}, 1));
    CHECK(draw(2, kAllOff & ~kReflectOff).IsAll({150, 75, 60, 255}, 1)); // this one only has that of the red part
    CHECK(draw(3, kAllOff & ~kReflectOff).IsAll({200, 100, 80, 255}, 1));
    CloseGraphics();
}

static void Alphas() {
    OpenDevice();
    Light light;
    light.first = light.diffuse = {200, 100, 80};
    const auto draw = [&](unsigned source, unsigned kinds) {
        return Picture([&](CommandWriter& writer) {
            SetLighting(writer, source, kinds, kAllOff & ~kFresnelOff);
            WriteHalves(writer, 3, 0.5f, 0.5f);
            SetLight(writer, 0, light);
            AddSurface(writer);
        });
    };
    CHECK(draw(1, 1 << 4 | 0b01 << 2).IsAll({200, 100, 80, 128}, 1));
    CHECK(draw(2, 1 << 4 | 0b01 << 2).IsAll({200, 100, 80, 255}, 1));
    CHECK(draw(1, 1 << 4 | 0b10 << 2).IsAll({200, 100, 80, 255}, 1));
    CHECK(draw(2, 1 << 4 | 0b10 << 2).IsAll({200, 100, 80, 128}, 1));
    CHECK(draw(1, 0 << 4 | 0b01 << 2).IsAll({200, 100, 80, 255}, 1)); // a kind without the table

    // Of several lights, the last one in the order sets it.
    const Picture several([&](CommandWriter& writer) {
        SetLighting(writer, 1, 1 << 4 | 0b01 << 2, kAllOff & ~kFresnelOff, 0x10, 2);
        writer.Write(kLightTableInputs, 3 << 12);
        WriteHalves(writer, 3, 0.25f, 0.75f);
        light.place = {4, 0, 3}; // 0.6
        SetLight(writer, 0, light);
        light.place = {24, 0, 7}; // 0.28
        SetLight(writer, 1, light);
        AddSurface(writer);
    });
    CHECK(several.IsAll({176, 88, 70, 64}, 1));
    CloseGraphics();
}

static void Narrowing() {
    OpenDevice();
    Light light;
    light.first = {200, 0, 0};
    light.second = {0, 200, 0};
    // The light and the viewer are both in front, so what is half way between them is 2 long. 1 / 4 is left.
    light.kind = kDirectional | kNarrowsFirst;
    CHECK(Highlight(light, 0, kAllOff, kNoChange).IsAll({50, 200, 0, 255}, 1));
    light.kind = kDirectional | kNarrowsSecond;
    CHECK(Highlight(light, 0, kAllOff, kNoChange).IsAll({200, 50, 0, 255}, 1));

    light.kind = kDirectional;
    light.place = {0, 0, -1};
    CHECK(Highlight(light, 0, kAllOff, kNoChange).IsAll({200, 200, 0, 255}, 1));
    CHECK(Highlight(light, 1 << 27, kAllOff, kNoChange).IsAll({0, 0, 0, 255}, 1)); // hidden from behind
    CloseGraphics();
}

// A light with a place, in the middle of the picture and as far in front of it as the picture is from there to its edge
static void Places() {
    OpenDevice();
    Light light;
    light.diffuse = {200, 200, 200};
    light.place = {0, 0, 0.5f}; // the surface is at -0.5
    light.kind = 0;
    const auto check = [&](bool hasDistance, const auto& getValue) {
        const Picture picture([&](CommandWriter& writer) {
            SetLighting(writer, 1, 0, hasDistance ? kAllOff & ~(1u << 24) : kAllOff);
            WriteStraightTable(writer, 16);
            light.distanceBias = 1.25f;
            light.distanceScale = -0.5f;
            SetLight(writer, 0, light);
            AddSurface(writer, {.hasPlaces = true});
        });
        for (int i = 0; i < kSize; i++) {
            const float x = (static_cast<float>(i) + 0.5f) / kSize * 2 - 1;
            const float y = 1.f / kSize; // the row above the middle
            const int value = static_cast<int>(std::lround(200 * getValue(std::sqrt(x * x + y * y + 1))));
            CHECK(picture.Has(i, kSize / 2, {value, value, value, 255}, 1));
        }
    };
    check(false, [](float distance) { return 1 / distance; }); // the cosine of the angle
    check(true, [](float distance) { return 1 / distance * (1.25f - 0.5f * distance); });
    CloseGraphics();
}

static void Spots() {
    OpenDevice();
    Light light;
    light.diffuse = {200, 200, 200};
    light.ambient = {20, 20, 20};
    light.spot = {0.8660254f, 0, 0.5f}; // 60 degrees away from the light's direction
    const auto draw = [&](unsigned kind, unsigned off) {
        return Picture([&](CommandWriter& writer) {
            SetLighting(writer, 1, kind << 4, off, 0x3);
            WriteStraightTable(writer, 8 + 3);
            writer.Write(kLightTableInputs, 4 << 8);
            SetLight(writer, 3, light);
            AddSurface(writer);
        });
    };
    CHECK(draw(0, kAllOff & ~(1u << 11)).IsAll({110, 110, 110, 255}, 1));
    CHECK(draw(0, kAllOff & ~(1u << 8)).IsAll({220, 220, 220, 255}, 1)); // another light's
    CHECK(draw(2, kAllOff & ~(1u << 11)).IsAll({220, 220, 220, 255}, 1)); // a kind without spots
    CloseGraphics();
}

static void Bumps() {
    OpenDevice();
    // A texture of one colour, which stands for a direction: 0.6 to the right, and a depth that should be 0.8
    const unsigned char pixel[] = {255, 128, 128, 204}; // alpha, blue, green, red
    auto* image = static_cast<unsigned char*>(GetGraphicsMemory(kImage, 8 * 8 * 4));
    for (int i = 0; i < 8 * 8 * 4; i++) {
        image[i] = pixel[i % 4];
    }
    FlushGraphicsMemory(kImage, 8 * 8 * 4);
    Light light;
    light.diffuse = {200, 200, 200};
    const auto draw = [&](unsigned kinds) {
        return Picture([&](CommandWriter& writer) {
            SetLighting(writer, 1, kinds | 1 << 22); // the second texture
            const unsigned texture[] = {0, 8 << 16 | 8, 0, 0, kImage / 8};
            writer.WriteFollowing(kTexture1, texture, 5);
            writer.Write(kTexture1Format, 0);
            writer.Write(kTexturesOn, 1 << 1);
            SetLight(writer, 0, light);
            AddSurface(writer);
        });
    };
    CHECK(draw(0).IsAll({200, 200, 200, 255}, 1));
    CHECK(draw(1 << 28).IsAll({160, 160, 160, 255}, 1));
    CHECK(draw(1 << 28 | 1 << 30).IsAll({1, 1, 1, 255}, 1)); // the texture's own depth is about 0
    CloseGraphics();
}

// Draws in one list, each with its own tables
static void TablesOfDraws() {
    OpenDevice();
    Light light;
    light.first = {200, 200, 200};
    const Picture picture([&](CommandWriter& writer) {
        SetLighting(writer, 2, 0, kAllOff & ~kFirstOff);
        SetLight(writer, 0, light);
        writer.Write(kScissor, 3);
        for (unsigned i = 0; i < 4; i++) {
            if (i != 2) { // which has that of the one before
                const float value = static_cast<float>(i + 1) / 8;
                WriteHalves(writer, 0, value, value);
            }
            const unsigned corners[] = {i * 4, (i * 4 + 3) | (kSize - 1) << 16};
            writer.WriteFollowing(kScissor + 1, corners, 2);
            if (i == 2) { // also after a draw to a new picture
                writer.Write(kColorAddress, (kVideoMemory + 0x20000) / 8);
                AddSurface(writer);
                writer.Write(kColorAddress, kColor / 8);
            }
            AddSurface(writer);
        }
    });
    for (int x = 0; x < kSize; x++) {
        constexpr int kValues[] = {25, 50, 50, 100};
        const int value = kValues[x / 4];
        CHECK(picture.Has(x, 5, {value, value, value, 255}, 1));
    }
    CloseGraphics();
}

typedef float FogValues[kFogTableSize + 1];

static void Fog() {
    OpenDevice();
    const auto draw = [](float depth, unsigned mode, const std::function<void(CommandWriter&)>& change = kNoChange) {
        return Picture([&](CommandWriter& writer) {
            FogValues values;
            for (int i = 0; i <= kFogTableSize; i++) {
                values[i] = 1 - static_cast<float>(i) / kFogTableSize;
            }
            writer.WriteFogTable(values);
            writer.Write(kFogColor, 0 | 100 << 8 | 200 << 16);
            writer.Write(kStageBuffer, mode);
            change(writer);
            AddDraw(writer, Cover({200, 100, 0, 77}, -depth));
        });
    };
    CHECK(draw(0, 5).IsAll({200, 100, 0, 77}, 1));
    CHECK(draw(0.25f, 5).IsAll({150, 100, 50, 77}, 1));
    CHECK(draw(1, 5).IsAll({0, 100, 200, 77}, 1));
    CHECK(draw(0.25f, 5 | 1 << 16).IsAll({50, 100, 150, 77}, 1));
    CHECK(draw(1, 0).IsAll({200, 100, 0, 77}));

    // Between two entries it goes in a straight line, up as well as down.
    const auto withEntries = [&](float first, float second) {
        return draw(64.5f / 128, 5, [=](CommandWriter& writer) {
            FogValues values = {};
            values[64] = first;
            values[65] = second;
            writer.WriteFogTable(values);
        });
    };
    CHECK(withEntries(0.25f, 0.75f).IsAll({100, 100, 100, 77}, 1));
    CHECK(withEntries(0.75f, 0.25f).IsAll({100, 100, 100, 77}, 1));
    CloseGraphics();
}

// A lit draw needs the vertices in another form than one without light.
static void SameVertices() {
    OpenDevice();
    // Two triangles of a strip over the whole picture, unturned at the bottom and turned to the light at the top. The
    // two corners there have opposite rotations, which are the same one.
    std::vector<Vertex> strip = {{{-1, -1, -0.5f, 1}}, {{1, -1, -0.5f, 1}}, {{-1, 1, -0.5f, 1}}, {{1, 1, -0.5f, 1}}};
    const Rotation rotations[] = {kUnturned, kUnturned, kRight, Opposite(kRight)};
    for (std::size_t i = 0; i < 4; i++) {
        std::copy(rotations[i].begin(), rotations[i].end(), strip[i].color);
    }
    Light light;
    light.diffuse = {200, 100, 50};
    light.place = {1, 0, 0};
    for (int i = 0; i < 3; i++) {
        const Picture picture([&](CommandWriter& writer) {
            AddSurface(writer); // for its program
            Store(kVertices, strip.data(), strip.size() * sizeof(Vertex));
            writer.Write(kTriangles, 1 << 8);
            SetLight(writer, 0, light);
            for (bool isLit : {false, true}) {
                SetLighting(writer, 1);
                writer.Write(kPixelLighting, isLit);
                writer.Write(kPixelLightingOff, !isLit);
                DrawStored(writer, 4);
            }
        });
        for (int x = 0; x < kSize; x++) {
            CHECK(picture.Has(x, 0, {200, 100, 50, 255}, 1));
        }
    }
    CloseGraphics();
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"diffuse", Diffuse}, {"rotations", Rotations}, {"highlights", Highlights},
                              {"table_sides", TableSides}, {"second_highlight", SecondHighlight}, {"alphas", Alphas},
                              {"narrowing", Narrowing}, {"places", Places}, {"spots", Spots}, {"bumps", Bumps},
                              {"tables_of_draws", TablesOfDraws}, {"same_vertices", SameVertices},
                              {"fog", Fog}};
    return RunCase(cases, argc, argv);
}
