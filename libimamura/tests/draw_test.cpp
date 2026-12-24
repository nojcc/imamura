// Draws with vertex programs, triangles and textures made here, and compares pixels. The chip's lists are the only way
// in, as for the game.
#include "device.h"

#include <functional>
#include <vector>

#include "imamura/commands.h"
#include "imamura/texture.h"
#include "shader_builder.h"

using namespace Imamura;

const int kSize = 16;
const unsigned kColor = kVideoMemory;
const unsigned kDepth = kVideoMemory + 0x10000;
const unsigned kList = kMainMemory;
const unsigned kVertices = kMainMemory + 0x40000;
const unsigned kImage = kMainMemory + 0x80000;

struct Vertex {
    float position[4];
    float color[4];
    float coordinates[2];
};

struct Pixel {
    int red, green, blue, alpha;
};

// A triangle over the whole picture
static std::vector<Vertex> Cover(Pixel color = {0, 0, 0, 0}, float z = -0.5f) {
    std::vector<Vertex> vertices;
    for (const auto& [x, y] : {std::pair{-1.f, -1.f}, {3.f, -1.f}, {-1.f, 3.f}}) {
        vertices.push_back({{x, y, z, 1},
                            {static_cast<float>(color.red) / 255, static_cast<float>(color.green) / 255,
                             static_cast<float>(color.blue) / 255, static_cast<float>(color.alpha) / 255},
                            {(x + 1) / 2, (y + 1) / 2}});
    }
    return vertices;
}

static void SetPicture(CommandWriter& writer, int width, int height) {
    writer.Write(kColorAddress, kColor / 8);
    writer.Write(kDepthAddress, kDepth / 8);
    writer.Write(kPictureSize, static_cast<unsigned>(width) | static_cast<unsigned>(height - 1) << 12 | 1 << 24);
    writer.Write(kColorFormat, 2);
    writer.Write(kDepthFormat, 3);
    const unsigned viewport[] = {GetFloat24(static_cast<float>(width) / 2), GetFloat24(2.f / static_cast<float>(width)),
                                 GetFloat24(static_cast<float>(height) / 2),
                                 GetFloat24(2.f / static_cast<float>(height))};
    writer.WriteFollowing(kViewportHalfWidth, viewport, 4);
    writer.Write(kViewportCorner, 0);
}

static void SetStage(CommandWriter& writer, unsigned stage, unsigned sources, unsigned operands = 0,
                     unsigned operations = 0, unsigned constant = 0, unsigned scales = 0) {
    const unsigned values[] = {sources, operands, operations, constant, scales};
    writer.WriteFollowing(stage, values, 5);
}

const unsigned kAllStages[] = {kStage0, kStage1, kStage2, kStage3, kStage4, kStage5};

// Everything that a draw needs. The first stage takes the vertices' colour and the others change nothing.
static void SetDefaults(CommandWriter& writer) {
    SetPicture(writer, kSize, kSize);
    writer.Write(kCulling, 0);
    writer.Write(kClipping, 0);
    writer.Write(kScissor, 0);
    writer.Write(kDepthScale, GetFloat24(-1));
    writer.Write(kDepthOffset, 0);
    writer.Write(kDepthKind, 1);
    writer.Write(kTexturesOn, 0);
    for (unsigned stage : kAllStages) {
        SetStage(writer, stage, stage == kStage0 ? 0 : 0x000F000F);
    }
    writer.Write(kStageBuffer, 0);
    writer.Write(kColorOperation, 0);
    writer.Write(kLogicOperation, 3);
    writer.Write(kAlphaTest, 0);
    writer.Write(kStencilTest, 0);
    writer.Write(kDepthTest, 0xF << 8);
    const unsigned access[] = {0xF, 0xF, 3, 3};
    writer.WriteFollowing(kColorRead, access, 4);
    writer.Write(kGeometryStage, 0);
    writer.Write(kTriangles, 0);
}

// The vertices are three attributes of floats in one array.
static void AddDraw(CommandWriter& writer, const std::vector<Vertex>& vertices, unsigned address = kVertices) {
    const unsigned size = static_cast<unsigned>(vertices.size() * sizeof(Vertex));
    std::memcpy(GetGraphicsMemory(address, size), vertices.data(), size);
    const unsigned arrays[] = {kMainMemory / 8,       0xF | 0xF << 4 | 7 << 8, 2u << 28,
                               address - kMainMemory, 0x210,                   sizeof(Vertex) << 16 | 3u << 28};
    writer.WriteFollowing(kVertexBase, arrays, 6);
    writer.Write(kInputCount, 2);
    writer.Write(kInputMap, 0x210);
    writer.Write(kFirstVertex, 0);
    writer.Write(kVertexCount, static_cast<unsigned>(vertices.size()));
    writer.Write(kDrawingMode, 0, 1);
    writer.Write(kDrawVertices, 1);
    writer.Write(kDrawingMode, 1, 1);
}

static void AddOutputs(ShaderBuilder& builder) {
    builder.AddOutput(0, 0, 0xF);
    builder.AddOutput(2, 1, 0xF);
    builder.AddOutput(3, 2, 0x3);
}

static void LoadProgram(CommandWriter& writer, const ShaderBuilder& builder) {
    const std::vector<unsigned char> file = builder.Build();
    CHECK(writer.LoadVertexProgram(file.data(), file.size(), 0));
}

// Hands on what the vertices have.
static void LoadPlainProgram(CommandWriter& writer) {
    ShaderBuilder builder;
    AddOutputs(builder);
    for (int i = 0; i < 3; i++) {
        builder.Add(kMove, Output(i), Input(i));
    }
    builder.AddFlow(kEnd);
    LoadProgram(writer, builder);
}

const unsigned kFillColor = 0x336699FF; // red in the highest byte
const Pixel kBackground = {0x33, 0x66, 0x99, 0xFF};

static void Fill(unsigned color = kFillColor, unsigned depth = 0x00FFFFFF, int count = kSize * kSize) {
    const unsigned size = static_cast<unsigned>(count) * 4;
    CHECK(FillGraphicsMemory(kColor, kColor + size, color, 4));
    CHECK(FillGraphicsMemory(kDepth, kDepth + size, depth, 4));
}

// Fills the picture, draws, and gets the pixels as the chip has them: the first row is the one at the top.
class Picture {
public:
    explicit Picture(const std::function<void(CommandWriter&)>& add, bool isFilled = true) {
        if (isFilled) {
            Fill();
        }
        CommandWriter writer(kList, 0x40000);
        SetDefaults(writer);
        LoadPlainProgram(writer);
        add(writer);
        const unsigned size = writer.Finish();
        CHECK(size != 0 && RunCommandList(kList, size));
        CHECK(GetMissingFeature(0) == nullptr);
        CHECK(TransferPicture(kColor, kSize, kSize, false, m_pixels));
    }

    Pixel Get(int x, int y) const {
        const unsigned char* pixel = &m_pixels[((kSize - 1 - x) * kSize + y) * 4]; // turned
        return {pixel[0], pixel[1], pixel[2], pixel[3]};
    }

    bool Has(int x, int y, Pixel expected, int tolerance = 0) const {
        const Pixel pixel = Get(x, y);
        const bool isSame = std::abs(pixel.red - expected.red) <= tolerance &&
                            std::abs(pixel.green - expected.green) <= tolerance &&
                            std::abs(pixel.blue - expected.blue) <= tolerance &&
                            std::abs(pixel.alpha - expected.alpha) <= tolerance;
        if (!isSame) {
            std::fprintf(stderr, "pixel %d, %d is %d %d %d %d and not %d %d %d %d\n", x, y, pixel.red, pixel.green,
                         pixel.blue, pixel.alpha, expected.red, expected.green, expected.blue, expected.alpha);
        }
        return isSame;
    }

    bool IsAll(Pixel expected, int tolerance = 0) const {
        for (int i = 0; i < kSize * kSize; i++) {
            if (!Has(i % kSize, i / kSize, expected, tolerance)) {
                return false;
            }
        }
        return true;
    }

private:
    unsigned char m_pixels[kSize * kSize * 4];
};

// Runs a program that puts its result in the colour.
static Picture RunProgram(const std::function<void(ShaderBuilder&)>& add,
                          const std::function<void(CommandWriter&)>& change = [](CommandWriter&) {}) {
    return Picture([&](CommandWriter& writer) {
        ShaderBuilder builder;
        AddOutputs(builder);
        add(builder);
        LoadProgram(writer, builder);
        change(writer);
        AddDraw(writer, Cover());
    });
}

static void SetConstant(ShaderBuilder& builder, int number, float x, float y, float z, float w) {
    builder.SetConstant(number, GetFloat24(x), GetFloat24(y), GetFloat24(z), GetFloat24(w));
}

// One instruction, with its result in the colour. The colour has no sign.
static bool Gives(Operation operation, Operand a, Operand b, Pixel expected) {
    return RunProgram([&](ShaderBuilder& builder) {
               SetConstant(builder, 0, 0.5f, 0.25f, 0.125f, 0.5f);
               SetConstant(builder, 1, 0.25f, 0.5f, 0.5f, 0.5f);
               SetConstant(builder, 2, 1.5f, 4, 16, -0.5f);
               builder.Add(kMove, Output(0), Input(0));
               builder.Add(kMove, ToTemporary(0), Constant(0));
               builder.Add(kMove, ToTemporary(1), Constant(1));
               const Operand first = operation >= kDotHomogeneousInverted ? Temporary(0) : a;
               builder.Add(operation, Output(1), first, b);
               builder.AddFlow(kEnd);
           }).IsAll(expected);
}

static void Instructions() {
    OpenDevice();
    const Operand a = Constant(0);  // 0.5, 0.25, 0.125, 0.5
    const Operand b = Temporary(1); // 0.25, 0.5, 0.5, 0.5
    CHECK(Gives(kAdd, a, b, {191, 191, 159, 255}));
    CHECK(Gives(kAdd, a, -b, {64, 64, 96, 0}));
    CHECK(Gives(kDot3, a, b, {80, 80, 80, 80}));
    CHECK(Gives(kDot4, a, b, {143, 143, 143, 143}));
    CHECK(Gives(kDotHomogeneous, a, b, {207, 207, 207, 207}));
    CHECK(Gives(kDotHomogeneousInverted, a, Constant(1), {207, 207, 207, 207}));
    CHECK(Gives(kMultiply, a, b, {32, 32, 16, 64}));
    CHECK(Gives(kSetGreaterEqual, a, b, {255, 0, 0, 255}));
    CHECK(Gives(kSetGreaterEqualInverted, a, Constant(1), {255, 0, 0, 255}));
    CHECK(Gives(kSetLess, a, b, {0, 255, 255, 0}));
    CHECK(Gives(kSetLessInverted, a, Constant(1), {0, 255, 255, 0}));
    CHECK(Gives(kMaximum, a, -b, {128, 64, 32, 128}));
    CHECK(Gives(kMinimum, a, b, {64, 64, 32, 128}));
    CHECK(Gives(kMove, Constant(0, "wzyx"), b, {128, 32, 64, 128}));
    // These use the first part and give all four the result.
    CHECK(Gives(kExponential, -Constant(0), b, {180, 180, 180, 180}));
    CHECK(Gives(kLogarithm, Constant(2), b, {149, 149, 149, 149}));
    CHECK(Gives(kReciprocal, Constant(2, "yxxx"), b, {64, 64, 64, 64}));
    CHECK(Gives(kReciprocalRoot, Constant(2, "zxxx"), b, {64, 64, 64, 64}));
    CHECK(Gives(kFloor, Constant(2, "xwwx"), b, {255, 255, 255, 255})); // 1, -1, -1, 1
    CHECK(Gives(kFloor, Constant(0), b, {0, 0, 0, 0}));
    CloseGraphics();
}

static void MultiplyAdd() {
    OpenDevice();
    for (bool isInverted : {false, true}) {
        const Picture picture = RunProgram([&](ShaderBuilder& builder) {
            SetConstant(builder, 0, 0.5f, 0.25f, 0.5f, 1);
            SetConstant(builder, 1, 0.25f, 0.5f, 0, 0.125f);
            builder.Add(kMove, Output(0), Input(0));
            builder.Add(kMove, ToTemporary(0), Constant(0));
            builder.Add(kMove, ToTemporary(1), Constant(1));
            builder.Add(kMove, Output(1), Constant(0));
            // Leaves the last part as it was.
            builder.AddMultiplyAdd(Output(1, "xyz"), Temporary(0), isInverted ? Temporary(1) : Constant(1),
                                   isInverted ? -Constant(1) : -Temporary(1));
            builder.AddFlow(kEnd);
        });
        CHECK(picture.IsAll({32, 96, 0, 255})); // -0.125, -0.375, 0, 1
    }
    CloseGraphics();
}

// 0 times infinity is 0, also inside of a sum.
static void Infinity() {
    OpenDevice();
    const Picture picture = RunProgram([](ShaderBuilder& builder) {
        SetConstant(builder, 0, 0, 0.25f, 0.5f, 1);
        builder.Add(kMove, Output(0), Input(0));
        builder.Add(kReciprocal, ToTemporary(0), Constant(0));
        builder.Add(kMultiply, ToTemporary(1), Temporary(0), Constant(0, "xxxx"));
        builder.Add(kAdd, Output(1, "x"), Constant(0, "y"), Temporary(1));
        builder.Add(kMove, ToTemporary(0, "yzw"), Constant(0, "xyz")); // infinity, 0.25, 0.5, 0.5
        builder.Add(kDot3, Output(1, "y"), Constant(0, "xyz"), Temporary(0, "xzw"));
        builder.Add(kSetLess, Output(1, "z"), Constant(0, "w"), Temporary(0, "x"));
        builder.AddMultiplyAdd(Output(1, "w"), Temporary(0, "x"), Temporary(1, "x"), Constant(0, "z"));
        builder.AddFlow(kEnd);
    });
    CHECK(picture.IsAll({64, 96, 255, 128})); // 0.25, 0.125 + 0.25, 1, 0.5
    CloseGraphics();
}

static void Addresses() {
    OpenDevice();
    const auto run = [](float x, float y, int number, int address) {
        return RunProgram([=](ShaderBuilder& builder) {
            SetConstant(builder, 0, x, y, 0, 0);
            SetConstant(builder, 10, 0.25f, 0.25f, 0.25f, 0.25f);
            SetConstant(builder, 12, 0.5f, 0.5f, 0.5f, 0.5f);
            builder.Add(kMove, Output(0), Input(0));
            builder.Add(kMoveAddress, ToTemporary(0, "xy"), Constant(0));
            builder.Add(kMove, Output(1), Constant(number, "xyzw", address));
            builder.AddFlow(kEnd);
        });
    };
    CHECK(run(2, 0, 10, 1).IsAll({128, 128, 128, 128}));
    CHECK(run(0, 2, 10, 1).IsAll({64, 64, 64, 64}));
    CHECK(run(0, 2, 10, 2).IsAll({128, 128, 128, 128}));
    CHECK(run(-2.75f, 0, 14, 1).IsAll({128, 128, 128, 128}));  // -2: towards 0
    CHECK(run(200, 0, 10, 1).IsAll({64, 64, 64, 64}));         // too far, as if it were 0
    CHECK(run(100, 0, 10, 1).IsAll({255, 255, 255, 255}));     // there is no constant 110
    CHECK(run(120, 0, 18, 1).IsAll({64, 64, 64, 64}));         // 138 is 10 again
    CloseGraphics();
}

// Runs a program with a condition. The result is 1 in the red part where it holds, and in the green one otherwise.
static bool Holds(int compareX, int compareY, FlagTest test, bool x, bool y) {
    const Picture picture = RunProgram([&](ShaderBuilder& builder) {
        SetConstant(builder, 0, 0.5f, 0.25f, 0, 1);
        SetConstant(builder, 1, 0.5f, 0.5f, 0, 1);
        builder.Add(kMove, Output(0), Input(0));
        builder.Add(kMove, Output(1), Constant(0, "zzzz"));
        builder.Add(kMove, ToTemporary(1), Constant(1));
        builder.AddCompare(compareX, compareY, Constant(0), Temporary(1)); // 0.5 and 0.5, 0.25 and 0.5
        const int position = builder.GetPosition();
        builder.AddFlowIf(kIf, test, x, y, position + 2, 1);
        builder.Add(kMove, Output(1, "x"), Constant(0, "w"));
        builder.Add(kMove, Output(1, "y"), Constant(0, "w"));
        builder.AddFlow(kEnd);
    });
    const bool isRed = picture.Get(0, 0).red == 255;
    CHECK(picture.IsAll({isRed ? 255 : 0, isRed ? 0 : 255, 0, 0}));
    return isRed;
}

static void Conditions() {
    OpenDevice();
    // Equal, not equal, less, less or equal, greater, greater or equal
    const bool isTrueForEqual[] = {true, false, false, true, false, true};
    const bool isTrueForLess[] = {false, true, true, true, false, false};
    for (int i = 0; i < 6; i++) {
        CHECK(Holds(i, 0, kFirst, true, false) == isTrueForEqual[i]);
        CHECK(Holds(0, i, kSecond, false, true) == isTrueForLess[i]);
    }
    // The first flag is on and the second is off.
    for (int i = 0; i < 4; i++) {
        const bool x = i & 1;
        const bool y = i & 2;
        CHECK(Holds(0, 0, kEither, x, y) == (x || !y));
        CHECK(Holds(0, 0, kBoth, x, y) == (x && !y));
        CHECK(Holds(0, 0, kFirst, x, y) == x);
        CHECK(Holds(0, 0, kSecond, x, y) == !y);
    }
    CloseGraphics();
}

static void Calls() {
    OpenDevice();
    for (bool isOn : {false, true}) {
        const Picture picture = RunProgram([&](ShaderBuilder& builder) {
            SetConstant(builder, 0, 0.25f, 0, 0, 1);
            // A function that adds 0.25 to register 0, and one that calls it twice and ends the program with a switch
            builder.Add(kAdd, ToTemporary(0), Constant(0, "xxxx"), Temporary(0));  // 0
            builder.AddFlow(kCall, 0, 1);                                          // 1
            builder.AddFlow(kCall, 0, 1);                                          // 2
            builder.Add(kMove, Output(1), Temporary(0));                           // 3
            builder.AddFlowNumber(kIfSwitch, 4, 6);                                // 4
            builder.AddFlow(kEnd);                                                 // 5
            builder.SetStart(6);
            builder.Add(kMove, Output(0), Input(0));                               // 6
            builder.Add(kMove, ToTemporary(0), Constant(0, "yyyy"));               // 7
            builder.AddFlow(kCall, 1, 5);                                          // 8
            builder.AddFlowNumber(kCallIfSwitch, 5, 0, 1);                         // 9
            builder.AddFlowNumber(kCallIfSwitch, 6, 0, 1);                         // 10
            builder.AddCompare(0, 0, Constant(0, "xxxx"), Temporary(1));           // 11: 0.25 and 0
            builder.AddFlowIf(kCallIf, kFirst, true, false, 0, 1);                 // 12
            builder.Add(kMove, Output(1), Temporary(0));                           // 13
            builder.AddFlow(kEnd);
            builder.SetSwitch(5);
            if (isOn) {
                builder.SetSwitch(4);
            }
        });
        const int value = isOn ? 128 : 191; // 0.5 when the program ended in the function, 0.75 otherwise
        CHECK(picture.IsAll({value, value, value, value}));
    }
    CloseGraphics();
}

static void Loops() {
    OpenDevice();
    // 3 times, with a counter that starts at 10 and grows by 2
    for (bool breaks : {false, true}) {
        const Picture picture = RunProgram([&](ShaderBuilder& builder) {
            builder.SetInteger(2, 2 | 10 << 8 | 2 << 16);
            SetConstant(builder, 0, 0, 0.25f, 0.125f, 1);
            SetConstant(builder, 10, 0.25f, 0, 0, 0.25f);
            SetConstant(builder, 12, 0, 0.25f, 0, 0.25f);
            SetConstant(builder, 14, 0, 0, 0.25f, 0.25f);
            builder.Add(kMove, Output(0), Input(0));
            builder.Add(kMove, ToTemporary(0), Constant(0, "xxxx"));
            builder.Add(kMove, ToTemporary(1), Constant(0, "yyyy"));
            const int start = builder.GetPosition();
            builder.AddFlowNumber(kLoop, 2, start + (breaks ? 3 : 1));
            builder.Add(kAdd, ToTemporary(0), Constant(0, "xyzw", 3), Temporary(0));
            if (breaks) {
                builder.AddCompare(0, 0, Constant(0, "yyyy"), Temporary(0, "yyyy")); // after the second time
                builder.AddFlowIf(kBreakIf, kFirst, true, false, 0);
            }
            builder.Add(kMove, Output(1), Temporary(0));
            builder.AddFlow(kEnd);
        });
        CHECK(picture.IsAll({64, 64, breaks ? 0 : 64, breaks ? 128 : 191}));
    }
    CloseGraphics();
}

static void Jumps() {
    OpenDevice();
    // Two jumps that overlap, in a function that a loop runs twice: each part that is run adds to its own part of the
    // result.
    for (int switches = 0; switches < 4; switches++) {
        const bool isFirst = switches & 1;
        const bool isSecond = switches & 2;
        const Picture picture = RunProgram([&](ShaderBuilder& builder) {
            SetConstant(builder, 0, 0.25f, 0, 0, 0);
            const auto addPart = [&](const char* part) {
                builder.Add(kAdd, ToTemporary(0, part), Constant(0, "xxxx"), Temporary(0));
            };
            builder.AddFlowNumber(kJumpIfSwitch, 3, 4);       // 0
            addPart("x");                                     // 1
            builder.AddFlowNumber(kJumpIfSwitch, 4, 5);       // 2
            addPart("y");                                     // 3
            addPart("z");                                     // 4
            addPart("w");                                     // 5
            builder.SetStart(6);
            builder.SetInteger(0, 1);
            builder.Add(kMove, Output(0), Input(0));          // 6
            builder.Add(kMove, ToTemporary(0), Constant(0, "yyyy"));
            builder.AddFlowNumber(kLoop, 0, 9);               // 8
            builder.AddFlow(kCall, 0, 6);                     // 9
            builder.Add(kMove, Output(1), Temporary(0));
            builder.AddFlow(kEnd);
            if (isFirst) {
                builder.SetSwitch(3);
            }
            if (isSecond) {
                builder.SetSwitch(4);
            }
        });
        CHECK(picture.IsAll({isFirst ? 0 : 128, isFirst || isSecond ? 0 : 128, !isFirst && isSecond ? 0 : 128, 128}));
    }
    // The same inside of the loop, by the flags, and past the end of the program
    const Picture picture = RunProgram([](ShaderBuilder& builder) {
        SetConstant(builder, 0, 0.25f, 0, 0, 1);
        builder.SetInteger(0, 1);
        builder.Add(kMove, Output(0), Input(0));                              // 0
        builder.Add(kMove, ToTemporary(0), Constant(0, "yyyy")); // 1
        builder.AddFlowNumber(kLoop, 0, 6);                                   // 2
        builder.AddCompare(0, 0, Constant(0, "xyyy"), Temporary(0));          // 3: only the second time
        builder.AddFlowIf(kJumpIf, kFirst, true, false, 6);                   // 4
        builder.Add(kAdd, ToTemporary(0, "xy"), Constant(0, "xxxx"), Temporary(0)); // 5
        builder.Add(kAdd, ToTemporary(0, "z"), Constant(0, "xxxx"), Temporary(0));  // 6
        builder.AddFlowIf(kJumpIf, kFirst, true, false, 9);                   // 7
        builder.AddFlow(kEnd);                                                // 8
        builder.Add(kMove, Output(1), Temporary(0));                          // 9
        builder.AddFlow(kEnd);
    });
    CHECK(picture.IsAll({64, 64, 128, 0}));
    CloseGraphics();
}

// The outputs that are off do not count, one output can have parts of two things, and what no output has is 1.
static void Outputs() {
    OpenDevice();
    const Picture picture([](CommandWriter& writer) {
        ShaderBuilder builder;
        SetConstant(builder, 0, 0.25f, 0.5f, -0.125f, 7);
        builder.AddOutput(0, 2, 0xF);
        builder.AddOutput(2, 5, 0x7); // the colour without its alpha
        builder.Add(kMove, Output(0), Constant(0));
        builder.Add(kMove, Output(2), Input(0));
        builder.Add(kMove, Output(5), Constant(0));
        builder.AddFlow(kEnd);
        LoadProgram(writer, builder);
        AddDraw(writer, Cover());
    });
    CHECK(picture.IsAll({64, 128, 32, 255}));
    CloseGraphics();
}

// 200, 100, 50, 64 from the constant and 100, 200, 30, 128 from the vertices
const unsigned kConstantColor = 0x403264C8;
const Pixel kVertexColor = {100, 200, 30, 128};

static Picture DrawStages(const std::function<void(CommandWriter&)>& set) {
    return Picture([&](CommandWriter& writer) {
        set(writer);
        AddDraw(writer, Cover(kVertexColor));
    });
}

static void StageOperations() {
    OpenDevice();
    // The colour's third operand is the constant's alpha, 64, and the alpha's third one the constant's red, 200.
    const Pixel expected[] = {
        {200, 100, 50, 64}, // the first
        {78, 78, 5, 32},    // times
        {255, 255, 80, 192},  // plus
        {172, 172, 0, 64},  // plus, minus 128
        {125, 174, 35, 77}, // from the second to the first by the third
        {100, 0, 20, 0},    // minus
        {58, 58, 58, 64},   // the product of the directions, for the colour
        {58, 58, 58, 58},   // and for all
        {142, 142, 69, 232}, // times and plus
        {64, 64, 20, 150}   // plus and times
    };
    for (unsigned i = 0; i < 10; i++) {
        const unsigned alpha = i == 6 || i == 7 ? 0 : i;
        const Picture picture = DrawStages([&](CommandWriter& writer) {
            SetStage(writer, kStage0, 0x0E0E0E0E & 0xF0F | 0x0E00 | 0x0E0E0000 | 0, 2 << 8 | 2 << 20, i | alpha << 16,
                     kConstantColor);
        });
        CHECK(picture.IsAll(expected[i]));
    }
    // Two and four times the result
    for (unsigned scale : {1u, 2u}) {
        const Picture picture = DrawStages([&](CommandWriter& writer) {
            SetStage(writer, kStage0, 0x000E000E, 0, 0, kConstantColor, scale | (scale - 1) << 16);
        });
        CHECK(picture.IsAll(scale == 1 ? Pixel{255, 200, 100, 64} : Pixel{255, 255, 200, 128}));
    }
    CloseGraphics();
}

static void StageOperands() {
    OpenDevice();
    const std::pair<unsigned, Pixel> colors[] = {
        {0, {200, 100, 50, 0}},   {1, {55, 155, 205, 0}},   {2, {64, 64, 64, 0}},    {3, {191, 191, 191, 0}},
        {4, {200, 200, 200, 0}},  {5, {55, 55, 55, 0}},     {8, {100, 100, 100, 0}}, {9, {155, 155, 155, 0}},
        {12, {50, 50, 50, 0}},    {13, {205, 205, 205, 0}}};
    const int alphas[] = {64, 191, 200, 55, 100, 155, 50, 205};
    for (unsigned i = 0; i < 10; i++) {
        Pixel expected = colors[i].second;
        expected.alpha = alphas[i % 8];
        const Picture picture = DrawStages([&](CommandWriter& writer) {
            SetStage(writer, kStage0, 0x000E000E, colors[i].first | (i % 8) << 12, 0, kConstantColor);
        });
        CHECK(picture.IsAll(expected));
    }
    CloseGraphics();
}

// Puts an image of one colour into a texture and turns it on. The memory has the alpha in the lowest byte.
static void SetTexture(CommandWriter& writer, int number, unsigned color, unsigned coordinatesBit = 0) {
    const unsigned address = kImage + static_cast<unsigned>(number) * 0x1000;
    CHECK(FillGraphicsMemory(address, address + 8 * 8 * 4, color, 4));
    const unsigned first[] = {kTexture0, kTexture1, kTexture2};
    const unsigned formats[] = {kTexture0Format, kTexture1Format, kTexture2Format};
    const unsigned values[] = {0, 8 << 16 | 8, 0, 0, address / 8};
    writer.WriteFollowing(first[number], values, 5);
    writer.Write(formats[number], kRgba8);
    writer.Write(kTexturesOn, 1u << number | coordinatesBit, 0xF);
}

static void StageSources() {
    OpenDevice();
    const auto draw = [](unsigned source, const std::function<void(CommandWriter&)>& set) {
        return DrawStages([&](CommandWriter& writer) {
            SetStage(writer, kStage0, source | source << 16, 0, 0, kConstantColor);
            set(writer);
        });
    };
    const auto nothing = [](CommandWriter&) {};
    CHECK(draw(0, nothing).IsAll(kVertexColor));
    CHECK(draw(14, nothing).IsAll({200, 100, 50, 64}));
    CHECK(draw(3, nothing).IsAll({0, 0, 0, 0})); // a texture that is off
    CHECK(draw(3, [](CommandWriter& writer) { SetTexture(writer, 0, 0x01020304); }).IsAll({1, 2, 3, 4}));
    CHECK(draw(4, [](CommandWriter& writer) { SetTexture(writer, 1, 0x05060708); }).IsAll({5, 6, 7, 8}));
    CHECK(draw(5, [](CommandWriter& writer) { SetTexture(writer, 2, 0x090A0B0C); }).IsAll({9, 10, 11, 12}));
    // The stage before, twice: 200 - 100, then 100 - 100 and so on
    const Picture picture = DrawStages([](CommandWriter& writer) {
        SetStage(writer, kStage0, 0x000E000E, 0, 0, kConstantColor);
        SetStage(writer, kStage4, 0x00EF000F | 0xE0 << 0, 0, 5, 0x00191919);
        SetStage(writer, kStage5, 0x000F00EF, 0, 5, 0x000A0A0A);
    });
    CHECK(picture.IsAll({165, 65, 15, 64}));
    // Nothing is before the first stage: its first two sources take the third one instead.
    CHECK(DrawStages([](CommandWriter& writer) {
              SetStage(writer, kStage0, 0x00000E0F, 0, 0, kConstantColor);
          }).IsAll({200, 100, 50, 128}));
    CloseGraphics();
}

static void Buffer() {
    OpenDevice();
    // The first stage saves its colour and the second its alpha. A stage sees what was saved two stages before it.
    const auto draw = [](unsigned stage) {
        return DrawStages([&](CommandWriter& writer) {
            writer.Write(kStageBufferColor, 0x04030201);
            SetStage(writer, kStage0, 0x000E000E, 0, 0, kConstantColor);
            SetStage(writer, kStage1, 0, 0, 0);
            writer.Write(kStageBuffer, 0b00100001 << 8);
            SetStage(writer, stage, 0x000D000D);
        });
    };
    CHECK(draw(kStage1).IsAll({1, 2, 3, 4}));
    CHECK(draw(kStage2).IsAll({200, 100, 50, 4}));
    CHECK(draw(kStage3).IsAll({200, 100, 50, 128}));
    CHECK(draw(kStage5).IsAll({200, 100, 50, 128}));
    CHECK(DrawStages([](CommandWriter& writer) {
              writer.Write(kStageBufferColor, 0x04030201);
              SetStage(writer, kStage0, 0x000D000D);
          }).IsAll({0, 0, 0, 0}));
    CloseGraphics();
}

static void Blending() {
    OpenDevice();
    const auto draw = [](unsigned blending, unsigned constant = 0) {
        return DrawStages([&](CommandWriter& writer) {
            writer.Write(kColorOperation, 1 << 8);
            writer.Write(kLogicOperation, 0);
            writer.Write(kBlending, blending);
            writer.Write(kBlendColor, constant);
        });
    };
    // 100, 200, 30, 128 over 51, 102, 153, 255. The factors are of the colour, then of the alpha.
    CHECK(draw(1 << 16 | 0 << 20 | 1 << 24 | 0u << 28).IsAll(kVertexColor));
    CHECK(draw(6 << 16 | 7 << 20 | 1 << 24 | 0u << 28).IsAll({76, 151, 91, 128}, 1));
    CHECK(draw(1 << 16 | 1 << 20 | 0 << 24 | 1u << 28).IsAll({151, 255, 183, 255}, 1));
    CHECK(draw(1 | 1 << 16 | 1 << 20 | 0 << 24 | 1u << 28).IsAll({49, 98, 0, 255}, 1));
    CHECK(draw(2 | 1 << 16 | 1 << 20 | 0 << 24 | 1u << 28).IsAll({0, 0, 123, 255}, 1));
    CHECK(draw(3 | 4 << 8).IsAll({51, 102, 30, 255}));
    CHECK(draw(4 | 3 << 8).IsAll({100, 200, 153, 128}));
    CHECK(draw(4 << 16 | 0 << 20 | 1 << 24).IsAll({20, 80, 18, 128}, 1)); // times what is there
    CHECK(draw(10 << 16 | 11 << 20 | 1 << 24, 0x00FF8000).IsAll({51, 151, 30, 128}, 1));
    CHECK(draw(12 << 16 | 13 << 20 | 12 << 24, 0x40FFFFFF).IsAll({63, 127, 122, 32}, 1));
    CloseGraphics();
}

static void AlphaTest() {
    OpenDevice();
    for (unsigned compare = 0; compare < 8; compare++) {
        for (int reference : {127, 128, 129}) {
            const Picture picture = DrawStages([&](CommandWriter& writer) {
                writer.Write(kAlphaTest, 1 | compare << 4 | static_cast<unsigned>(reference) << 8);
            });
            const bool passes[] = {false,           true,             128 == reference, 128 != reference,
                                   128 < reference, 128 <= reference, 128 > reference,  128 >= reference};
            CHECK(picture.IsAll(passes[compare] ? kVertexColor : kBackground));
        }
    }
    CloseGraphics();
}

static void DepthTest() {
    OpenDevice();
    const Pixel far = {10, 0, 0, 255};
    const Pixel near = {0, 10, 0, 255};
    // The nearer triangle comes first. Depth is 0.25 for it and 0.75 for the other one.
    const auto draw = [&](unsigned test, unsigned writes = 3) {
        return Picture([&](CommandWriter& writer) {
            writer.Write(kDepthTest, test | 0xF << 8);
            writer.Write(kDepthWrite, writes);
            AddDraw(writer, Cover(near, -0.25f));
            AddDraw(writer, Cover(far, -0.75f), kVertices + 0x1000);
        });
    };
    CHECK(draw(1 | 4 << 4 | 1 << 12).IsAll(near));
    CHECK(draw(1 | 4 << 4).IsAll(far));              // writes no depth
    CHECK(draw(1 | 4 << 4 | 1 << 12, 0).IsAll(far)); // may write none
    CHECK(draw(1 | 6 << 4 | 1 << 12).IsAll(kBackground));
    CHECK(draw(1 | 3 << 4 | 1 << 12).IsAll(far));
    CHECK(draw(0).IsAll(far));
    // Without the test the depth is written too, which the third triangle finds.
    const Picture picture([&](CommandWriter& writer) {
        writer.Write(kDepthTest, 0xF << 8 | 1 << 12);
        AddDraw(writer, Cover(near, -0.25f));
        writer.Write(kDepthTest, 1 | 4 << 4 | 0xF << 8);
        AddDraw(writer, Cover(far, -0.75f), kVertices + 0x1000);
    });
    CHECK(picture.IsAll(near));
    // Only the colours that are on
    CHECK(Picture([&](CommandWriter& writer) {
              writer.Write(kDepthTest, 0b0101 << 8);
              AddDraw(writer, Cover(kVertexColor));
          }).IsAll({100, 102, 30, 255}));
    CloseGraphics();
}

static void StencilTest() {
    OpenDevice();
    const auto setTest = [](CommandWriter& writer, unsigned compare, unsigned reference, unsigned operations) {
        writer.Write(kStencilTest, 1 | compare << 4 | 0xFF << 8 | reference << 16 | 0xFFu << 24);
        writer.Write(kStencilOperations, operations);
    };
    // The left half gets a 5 when it is drawn, then only what has a 5 is drawn.
    const Picture picture([&](CommandWriter& writer) {
        setTest(writer, 1, 5, 2 << 8);
        writer.Write(kScissor, 3);
        writer.Write(kScissor + 1, 0);
        writer.Write(kScissor + 2, 7 | 15 << 16);
        AddDraw(writer, Cover());
        writer.Write(kScissor, 0);
        setTest(writer, 2, 5, 0);
        AddDraw(writer, Cover(kVertexColor), kVertices + 0x1000);
    });
    for (int i = 0; i < kSize * kSize; i++) {
        CHECK(picture.Has(i % kSize, i / kSize, i % kSize < 8 ? kVertexColor : kBackground));
    }
    // The three results have an operation each: the test fails, the depth fails, both pass.
    const auto count = [&](unsigned stencil, unsigned depth, unsigned operations, unsigned expected) {
        CHECK(Picture([&](CommandWriter& writer) {
                  setTest(writer, 1, 9, 2 << 8);
                  AddDraw(writer, Cover());
                  setTest(writer, stencil, 9, operations);
                  writer.Write(kDepthTest, 1 | depth << 4 | 0xF << 8);
                  AddDraw(writer, Cover(), kVertices + 0x1000);
                  writer.Write(kDepthTest, 0xF << 8);
                  setTest(writer, 2, expected, 0);
                  AddDraw(writer, Cover(kVertexColor), kVertices + 0x2000);
              }).IsAll(kVertexColor));
    };
    count(0, 1, 3 | 1 << 4 | 1 << 8, 10);
    count(1, 0, 1 | 4 << 4 | 1 << 8, 8);
    count(1, 1, 1 | 1 << 4 | 5 << 8, 0xF6);
    CloseGraphics();
}

static void CullingAndTurns() {
    OpenDevice();
    std::vector<Vertex> turned = Cover(kVertexColor); // counterclockwise before
    std::swap(turned[1], turned[2]);
    for (unsigned culling : {0u, 1u, 2u}) {
        const auto draw = [&](const std::vector<Vertex>& vertices) {
            return Picture([&](CommandWriter& writer) {
                writer.Write(kCulling, culling);
                AddDraw(writer, vertices);
            });
        };
        CHECK(draw(Cover(kVertexColor)).IsAll(culling == 1 ? kBackground : kVertexColor));
        CHECK(draw(turned).IsAll(culling == 2 ? kBackground : kVertexColor));
    }
    CloseGraphics();
}

static void Areas() {
    OpenDevice();
    // The chip counts from the lower left corner: columns 2 to 5 and rows 1 to 8.
    const auto isInside = [](int x, int y) { return x >= 2 && x <= 5 && kSize - 1 - y >= 1 && kSize - 1 - y <= 8; };
    const Picture scissor([](CommandWriter& writer) {
        writer.Write(kScissor, 3);
        writer.Write(kScissor + 1, 2 | 1 << 16);
        writer.Write(kScissor + 2, 5 | 8 << 16);
        AddDraw(writer, Cover(kVertexColor));
    });
    const Picture viewport([](CommandWriter& writer) {
        const unsigned values[] = {GetFloat24(2), GetFloat24(0.5f), GetFloat24(4), GetFloat24(0.25f)};
        writer.WriteFollowing(kViewportHalfWidth, values, 4);
        writer.Write(kViewportCorner, 2 | 1 << 16);
        std::vector<Vertex> square = Cover(kVertexColor);
        square[1].position[0] = square[2].position[1] = 1;
        square.insert(square.end(), {square[1], square[1], square[2]});
        square[4].position[1] = 1;
        AddDraw(writer, square);
    });
    for (int y = 0; y < kSize; y++) {
        for (int x = 0; x < kSize; x++) {
            CHECK(scissor.Has(x, y, isInside(x, y) ? kVertexColor : kBackground));
            CHECK(viewport.Has(x, y, isInside(x, y) ? kVertexColor : kBackground));
        }
    }
    CloseGraphics();
}

static void Clipping() {
    OpenDevice();
    // The depth goes from 0.5 at the left to -1.5 at the right. The chip keeps 0 to -1: columns 4 to 11.
    std::vector<Vertex> slope = Cover(kVertexColor);
    for (Vertex& vertex : slope) {
        vertex.position[2] = -0.5f - vertex.position[0];
    }
    const Picture picture([&](CommandWriter& writer) { AddDraw(writer, slope); });
    // One more plane: x + 0.25 w, columns 6 and up
    const Picture plane([&](CommandWriter& writer) {
        const unsigned values[] = {1, GetFloat24(1), 0, 0, GetFloat24(0.25f)};
        writer.WriteFollowing(kClipping, values, 5);
        AddDraw(writer, slope);
    });
    for (int i = 0; i < kSize * kSize; i++) {
        const int x = i % kSize;
        CHECK(picture.Has(x, i / kSize, x >= 4 && x < 12 ? kVertexColor : kBackground));
        CHECK(plane.Has(x, i / kSize, x >= 6 && x < 12 ? kVertexColor : kBackground));
    }
    CloseGraphics();
}

// A texture of 8 by 8 with an own colour for each quarter, from the top left along the rows. The chip's order has the
// pixels of a tile by the bits of x and y in turns, so each quarter is 16 pixels in a row.
static void StoreQuarters(unsigned address, const unsigned (&colors)[4]) {
    unsigned pixels[64];
    for (int i = 0; i < 64; i++) {
        pixels[i] = colors[i / 16];
    }
    std::memcpy(GetGraphicsMemory(address, sizeof(pixels)), pixels, sizeof(pixels));
    FlushGraphicsMemory(address, sizeof(pixels));
}

const unsigned kQuarters[4] = {0xFF0000FF, 0x00FF00FF, 0x0000FFFF, 0xFFFFFFFF};
const Pixel kQuarterColors[4] = {{255, 0, 0, 255}, {0, 255, 0, 255}, {0, 0, 255, 255}, {255, 255, 255, 255}};

// Draws the texture over the whole picture with coordinates from 0 to the scale.
static Picture DrawTexture(unsigned parameters, float scale = 1, float offset = 0) {
    return Picture([&](CommandWriter& writer) {
        SetTexture(writer, 0, 0);
        StoreQuarters(kImage, kQuarters);
        writer.Write(kTexture0 + 2, parameters);
        SetStage(writer, kStage0, 0x00030003);
        std::vector<Vertex> vertices = Cover();
        for (Vertex& vertex : vertices) {
            vertex.coordinates[0] = vertex.coordinates[0] * scale + offset;
            vertex.coordinates[1] = vertex.coordinates[1] * scale + offset;
        }
        AddDraw(writer, vertices);
    });
}

static void Coordinates() {
    OpenDevice();
    // Coordinates start at the lower left corner of a texture, so it is drawn upright.
    const Picture plain = DrawTexture(0);
    // From -1 to 3 texture widths, wrapped: the edge's colour, again from the start, and turned round
    const Picture edge = DrawTexture(0, 4, -1);
    const Picture repeated = DrawTexture(2 << 12 | 2 << 8, 4, -1);
    const Picture mirrored = DrawTexture(3 << 12 | 3 << 8, 4, -1);
    const Picture mixed = DrawTexture(2 << 12, 4, -1); // only to the side
    for (int y = 0; y < kSize; y++) {
        for (int x = 0; x < kSize; x++) {
            const auto at = [](bool isRight, bool isLow) { return kQuarterColors[isRight + 2 * isLow]; };
            const int up = kSize - 1 - y; // from the bottom
            CHECK(plain.Has(x, y, at(x >= 8, y >= 8)));
            // 4 pixels for one width of the texture, which starts at pixel 4
            const bool repeatsRight = x % 4 >= 2;
            const bool repeatsLow = up % 4 < 2;
            CHECK(edge.Has(x, y, at(x >= 6, up < 6)));
            CHECK(repeated.Has(x, y, at(repeatsRight, repeatsLow)));
            CHECK(mirrored.Has(x, y, at(repeatsRight == (x / 4 % 2 == 1), repeatsLow == (up / 4 % 2 == 1))));
            CHECK(mixed.Has(x, y, at(repeatsRight, up < 6)));
        }
    }
    // The third texture can use the coordinates of the second. No output has those here, so they are 1.
    for (unsigned bit : {0u, 1u << 13}) {
        const Picture picture([&](CommandWriter& writer) {
            ShaderBuilder builder;
            builder.AddOutput(0, 0, 0xF);
            builder.AddOutput(5, 1, 0x3);
            builder.AddOutput(6, 2, 0x3);
            SetConstant(builder, 0, 0.25f, 0.75f, 0.75f, 0.25f);
            builder.Add(kMove, Output(0), Input(0));
            builder.Add(kMove, Output(1), Constant(0));
            builder.Add(kMove, Output(2), Constant(0, "zwww"));
            builder.AddFlow(kEnd);
            LoadProgram(writer, builder);
            SetTexture(writer, 2, 0, bit);
            StoreQuarters(kImage + 0x2000, kQuarters);
            SetStage(writer, kStage0, 0x00050005);
            AddDraw(writer, Cover());
        });
        CHECK(picture.IsAll(kQuarterColors[bit ? 0 : 3])); // the top left, or the lower right
    }
    CloseGraphics();
}

static void Filters() {
    OpenDevice();
    // Twice as large: with a smooth filter the pixels next to the middle are mixed.
    const Picture sharp = DrawTexture(0);
    const Picture smooth = DrawTexture(1 << 1);
    CHECK(sharp.Has(7, 0, {255, 0, 0, 255}) && smooth.Has(5, 0, {255, 0, 0, 255}));
    CHECK(smooth.Has(7, 0, {191, 64, 0, 255}, 2) && smooth.Has(8, 0, {64, 191, 0, 255}, 2));
    // Half as large, and moved so that the middle of a pixel is between red and green
    CHECK(DrawTexture(2 << 12 | 2 << 8 | 1 << 2, 4, 0.125f).Has(1, 1, {128, 128, 0, 255}, 2));
    const Pixel pixel = DrawTexture(2 << 12 | 2 << 8 | 1 << 1, 4, 0.125f).Get(1, 1);
    CHECK(pixel.red + pixel.green == 255 && (pixel.red == 0 || pixel.green == 0));
    CloseGraphics();
}

static void Levels() {
    OpenDevice();
    // 16 by 16 in red, then 8 by 8 in green
    const auto draw = [](unsigned levels, float scale, unsigned parameters) {
        return Picture([&](CommandWriter& writer) {
            const unsigned end = kImage + 16 * 16 * 4;
            CHECK(FillGraphicsMemory(kImage, end, 0xFF0000FF, 4));
            CHECK(FillGraphicsMemory(end, end + 8 * 8 * 4, 0x00FF00FF, 4));
            const unsigned values[] = {0, 16 << 16 | 16, 2 << 12 | 2 << 8 | parameters, levels, kImage / 8};
            writer.WriteFollowing(kTexture0, values, 5);
            writer.Write(kTexture0Format, kRgba8);
            writer.Write(kTexturesOn, 1);
            SetStage(writer, kStage0, 0x00030003);
            std::vector<Vertex> vertices = Cover();
            for (Vertex& vertex : vertices) {
                vertex.coordinates[0] *= scale;
                vertex.coordinates[1] *= scale;
            }
            AddDraw(writer, vertices);
        });
    };
    const Pixel red = {255, 0, 0, 255};
    const Pixel green = {0, 255, 0, 255};
    CHECK(draw(1 << 16, 1, 0).IsAll(red));
    CHECK(draw(1 << 16, 2, 0).IsAll(green));
    CHECK(draw(0, 2, 0).IsAll(red));                     // there is only one
    CHECK(draw(1 << 16 | 1 << 24, 1, 0).IsAll(green));   // begins at the second
    CHECK(draw(1 << 16 | 0x100, 1, 0).IsAll(green));     // one level smaller
    CHECK(draw(1 << 16 | 0x1F00, 2, 0).IsAll(red));      // one level larger
    CHECK(draw(1 << 16 | 0x80, 1, 1 << 24).IsAll({128, 128, 0, 255}, 2)); // between two
    CloseGraphics();
}

static void Transfer() {
    OpenDevice();
    // A picture of 32 by 24 pixels, with every other column in another colour, and the top left corner in a third
    const int width = 32;
    const int height = 24;
    Fill(0x000000FF, 0xFFFFFF, width * height);
    CommandWriter writer(kList, 0x40000);
    SetDefaults(writer);
    SetPicture(writer, width, height);
    LoadPlainProgram(writer);
    writer.Write(kScissor, 3);
    for (unsigned x = 0; x < width; x += 2) {
        writer.Write(kScissor + 1, x);
        writer.Write(kScissor + 2, x | 23 << 16);
        AddDraw(writer, Cover({100, 200, 0, 255}), kVertices);
    }
    writer.Write(kScissor + 1, 0 | 20 << 16);
    writer.Write(kScissor + 2, 1 | 23 << 16);
    AddDraw(writer, Cover({0, 0, 80, 255}), kVertices + 0x1000);
    CHECK(RunCommandList(kList, writer.Finish()));
    CHECK(GetMissingFeature(0) == nullptr);

    // The rows become columns, and the first column the last row.
    std::vector<unsigned char> pixels(width * height * 4);
    const auto has = [&](int x, int y, Pixel expected) {
        const unsigned char* pixel = &pixels[static_cast<std::size_t>(y * height + x) * 4];
        return pixel[0] == expected.red && pixel[1] == expected.green && pixel[2] == expected.blue &&
               pixel[3] == expected.alpha;
    };
    CHECK(TransferPicture(kColor, width, height, false, pixels.data()));
    for (int y = 0; y < width; y++) {
        for (int x = 0; x < height; x++) {
            const int column = width - 1 - y;
            CHECK(has(x, y, column < 2 && x < 4       ? Pixel{0, 0, 80, 255}
                            : column % 2 == 0         ? Pixel{100, 200, 0, 255}
                                                      : Pixel{0, 0, 0, 255}));
        }
    }
    CHECK(TransferPicture(kColor, width, height, true, pixels.data()));
    for (int y = 0; y < width / 2; y++) {
        for (int x = 0; x < height; x++) {
            CHECK(has(x, y, y == width / 2 - 1 && x < 4 ? Pixel{0, 0, 80, 255} : Pixel{50, 100, 0, 255}));
        }
    }
    // A picture that was only filled since, and ones that are not there
    Fill(0x01020304, 0, width * height);
    CHECK(TransferPicture(kColor, width, height, true, pixels.data()));
    CHECK(has(0, 0, {1, 2, 3, 4}) && has(height - 1, width / 2 - 1, {1, 2, 3, 4}));
    CHECK(!TransferPicture(kColor, height, width, false, pixels.data()));
    CHECK(!TransferPicture(kDepth, width, height, false, pixels.data()));
    CHECK(!TransferPicture(kColor + 8, width, height, false, pixels.data()));
    CloseGraphics();
}

static void Memory() {
    OpenDevice();
    const auto draw = [](bool isFilled = true) {
        return Picture([](CommandWriter& writer) {
            const unsigned values[] = {0, 8 << 16 | 8, 0, 0, kImage / 8};
            writer.WriteFollowing(kTexture0, values, 5);
            writer.Write(kTexture0Format, kRgba8);
            writer.Write(kTexturesOn, 1);
            SetStage(writer, kStage0, 0x00030003);
            AddDraw(writer, Cover());
        }, isFilled);
    };
    CHECK(FillGraphicsMemory(kImage, kImage + 256, 0x01020304, 4));
    CHECK(draw().IsAll({1, 2, 3, 4}));
    // A texture stays as it is until the memory is said to have changed.
    std::memset(GetGraphicsMemory(kImage, 256), 9, 256);
    CHECK(draw().IsAll({1, 2, 3, 4}));
    FlushGraphicsMemory(kImage - 16, 16);
    FlushGraphicsMemory(kImage + 256, 16);
    CHECK(draw().IsAll({1, 2, 3, 4}));
    FlushGraphicsMemory(kImage + 255, 1);
    CHECK(draw().IsAll({9, 9, 9, 9}));

    // The pictures keep what was drawn from one list to the next.
    const Picture first([](CommandWriter& writer) {
        writer.Write(kScissor, 3);
        writer.Write(kScissor + 1, 0);
        writer.Write(kScissor + 2, 7 | 15 << 16);
        AddDraw(writer, Cover(kVertexColor));
    });
    CHECK(first.Has(0, 0, kVertexColor) && first.Has(8, 0, kBackground));
    const Picture second([](CommandWriter&) {}, false);
    CHECK(second.Has(0, 0, kVertexColor) && second.Has(8, 0, kBackground));

    // Values of 2 and 3 bytes
    CHECK(FillGraphicsMemory(kImage, kImage + 6, 0x030201, 3));
    CHECK(std::memcmp(GetGraphicsMemory(kImage, 6), "\1\2\3\1\2\3", 6) == 0);
    CHECK(FillGraphicsMemory(kImage, kImage + 4, 0x0504, 2));
    CHECK(std::memcmp(GetGraphicsMemory(kImage, 6), "\4\5\4\5\2\3", 6) == 0);
    CHECK(!FillGraphicsMemory(0x1000, 0x2000, 0, 4) && !FillGraphicsMemory(kImage, kImage - 4, 0, 4));
    CHECK(!FillGraphicsMemory(kImage, kImage + 4, 0, 1));
    CloseGraphics();
}

static void Indices() {
    OpenDevice();
    const unsigned short indices[] = {5, 3, 4};
    std::memcpy(GetGraphicsMemory(kVertices + 0x8000, sizeof(indices)), indices, sizeof(indices));
    const Picture picture([](CommandWriter& writer) {
        std::vector<Vertex> vertices = Cover();
        for (const Vertex& vertex : Cover(kVertexColor)) {
            vertices.push_back(vertex);
        }
        AddDraw(writer, vertices);
        writer.Write(kIndices, (kVertices + 0x8000 - kMainMemory) | 1u << 31);
        writer.Write(kVertexCount, 3);
        writer.Write(kDrawingMode, 0, 1);
        writer.Write(kDrawIndexed, 1);
        writer.Write(kDrawingMode, 1, 1);
    });
    CHECK(picture.IsAll(kVertexColor));
    CloseGraphics();
}

static bool RunList(const std::function<void(CommandWriter&)>& add) {
    Fill();
    CommandWriter writer(kList, 0x40000);
    SetDefaults(writer);
    LoadPlainProgram(writer);
    add(writer);
    return RunCommandList(kList, writer.Finish());
}

static void Missing() {
    OpenDevice();
    // A draw that needs what the library does not have is left out and the others are not. Each name comes once.
    CHECK(RunList([](CommandWriter& writer) {
        AddDraw(writer, Cover(kVertexColor));
        writer.Write(kStageBuffer, 5);
        AddDraw(writer, Cover(), kVertices + 0x1000);
        AddDraw(writer, Cover(), kVertices + 0x1000);
        writer.Write(kStageBuffer, 0);
        writer.Write(kColorOperation, 1 << 8);
        writer.Write(kBlending, 10 << 16 | 12 << 20);
        AddDraw(writer, Cover(), kVertices + 0x1000);
    }));
    CHECK(std::strcmp(GetMissingFeature(0), "fog") == 0);
    CHECK(std::strstr(GetMissingFeature(1), "constant colour and its alpha"));
    CHECK(!GetMissingFeature(2) && !GetMissingFeature(-1));
    unsigned char pixels[kSize * kSize * 4];
    CHECK(TransferPicture(kColor, kSize, kSize, false, pixels));
    CHECK(pixels[0] == kVertexColor.red && pixels[3] == kVertexColor.alpha);
    CloseGraphics();
    CHECK(!GetMissingFeature(0));
}

static void Refused() {
    CHECK(!RunCommandList(kList, 16)); // not open
    OpenDevice();
    const auto isRefused = [](const std::function<void(CommandWriter&)>& change) {
        const bool isRun = RunList([&](CommandWriter& writer) {
            AddDraw(writer, Cover(kVertexColor));
            change(writer);
            AddDraw(writer, Cover(), kVertices + 0x1000);
        });
        unsigned char pixels[kSize * kSize * 4];
        CHECK(TransferPicture(kColor, kSize, kSize, false, pixels));
        CHECK(pixels[0] == kVertexColor.red); // the draw before is there
        return !isRun;
    };
    CHECK(!isRefused([](CommandWriter& writer) { writer.Write(kDepthTest, 0); }));
    CHECK(isRefused([](CommandWriter& writer) { writer.Write(kColorAddress, 0); }));
    CHECK(isRefused([](CommandWriter& writer) { writer.Write(kDepthAddress, (kVideoMemory + kVideoMemorySize) / 8); }));
    CHECK(!isRefused([](CommandWriter& writer) { writer.Write(kPictureSize, 15 << 12); })); // nothing to draw to
    CHECK(isRefused([](CommandWriter& writer) {
        SetTexture(writer, 0, 0);
        SetStage(writer, kStage0, 0x00030003);
        writer.Write(kTexture0 + 4, 0);
    }));
    CHECK(isRefused([](CommandWriter& writer) {
        SetTexture(writer, 0, 0);
        SetStage(writer, kStage0, 0x00030003);
        writer.Write(kTexture0 + 1, 7 << 16 | 8);
    }));
    CHECK(isRefused([](CommandWriter& writer) {
        ShaderBuilder builder;
        AddOutputs(builder);
        builder.Add(kLight, Output(0), Input(0));
        builder.AddFlow(kEnd);
        LoadProgram(writer, builder);
    }));
    CloseGraphics();
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"instructions", Instructions},
                              {"multiply_add", MultiplyAdd},
                              {"infinity", Infinity},
                              {"addresses", Addresses},
                              {"conditions", Conditions},
                              {"calls", Calls},
                              {"loops", Loops},
                              {"jumps", Jumps},
                              {"outputs", Outputs},
                              {"stage_operations", StageOperations},
                              {"stage_operands", StageOperands},
                              {"stage_sources", StageSources},
                              {"buffer", Buffer},
                              {"blending", Blending},
                              {"alpha_test", AlphaTest},
                              {"depth_test", DepthTest},
                              {"stencil_test", StencilTest},
                              {"culling", CullingAndTurns},
                              {"areas", Areas},
                              {"clipping", Clipping},
                              {"coordinates", Coordinates},
                              {"filters", Filters},
                              {"levels", Levels},
                              {"transfer", Transfer},
                              {"memory", Memory},
                              {"indices", Indices},
                              {"missing", Missing},
                              {"refused", Refused}};
    return RunCase(cases, argc, argv);
}
