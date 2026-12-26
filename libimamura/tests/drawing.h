// Draws with vertex programs and triangles made in the tests, and gives them the pixels. The chip's lists are the only
// way in, as for the game.
#pragma once

#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <utility>
#include <vector>

#include "device.h"
#include "imamura/commands.h"
#include "shader_builder.h"

using namespace Imamura;

inline constexpr int kSize = 16;
inline constexpr unsigned kColor = kVideoMemory;
inline constexpr unsigned kDepth = kVideoMemory + 0x10000;
inline constexpr unsigned kList = kMainMemory;
inline constexpr unsigned kVertices = kMainMemory + 0x40000;
inline constexpr unsigned kImage = kMainMemory + 0x80000;

struct Vertex {
    float position[4];
    float color[4];
    float coordinates[2];
};

struct Pixel {
    int red, green, blue, alpha;
};

// A triangle over the whole picture
inline std::vector<Vertex> Cover(Pixel color = {0, 0, 0, 0}, float z = -0.5f) {
    std::vector<Vertex> vertices;
    for (const auto& [x, y] : {std::pair{-1.f, -1.f}, {3.f, -1.f}, {-1.f, 3.f}}) {
        vertices.push_back({{x, y, z, 1},
                            {static_cast<float>(color.red) / 255, static_cast<float>(color.green) / 255,
                             static_cast<float>(color.blue) / 255, static_cast<float>(color.alpha) / 255},
                            {(x + 1) / 2, (y + 1) / 2}});
    }
    return vertices;
}

inline void SetPicture(CommandWriter& writer, int width, int height) {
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

inline void SetStage(CommandWriter& writer, unsigned stage, unsigned sources, unsigned operands = 0,
                     unsigned operations = 0, unsigned constant = 0, unsigned scales = 0) {
    const unsigned values[] = {sources, operands, operations, constant, scales};
    writer.WriteFollowing(stage, values, 5);
}

inline constexpr unsigned kAllStages[] = {kStage0, kStage1, kStage2, kStage3, kStage4, kStage5};

// Everything that a draw needs. The first stage takes the vertices' colour and the others change nothing.
inline void SetDefaults(CommandWriter& writer) {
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

// Writes to the graphics memory, and says so.
inline void Store(unsigned address, const void* data, std::size_t size) {
    std::memcpy(GetGraphicsMemory(address, static_cast<unsigned>(size)), data, size);
    FlushGraphicsMemory(address, static_cast<unsigned>(size));
}

// Draws vertices that are in the memory. Their three attributes of floats each have an array, as in the game.
inline void DrawStored(CommandWriter& writer, unsigned count, unsigned address = kVertices) {
    const unsigned start = address - kMainMemory;
    constexpr unsigned kOffsets[] = {offsetof(Vertex, position), offsetof(Vertex, color),
                                     offsetof(Vertex, coordinates)};
    constexpr unsigned kForm = sizeof(Vertex) << 16 | 1u << 28;
    const unsigned arrays[] = {kMainMemory / 8,     0xF | 0xF << 4 | 7 << 8, 2u << 28,
                               start + kOffsets[0], 0,                       kForm,
                               start + kOffsets[1], 1,                       kForm,
                               start + kOffsets[2], 2,                       kForm};
    writer.WriteFollowing(kVertexBase, arrays, 12);
    writer.Write(kInputCount, 2);
    writer.Write(kInputMap, 0x210);
    writer.Write(kFirstVertex, 0);
    writer.Write(kVertexCount, count);
    writer.Write(kDrawingMode, 0, 1);
    writer.Write(kDrawVertices, 1);
    writer.Write(kDrawingMode, 1, 1);
}

inline void AddDraw(CommandWriter& writer, const std::vector<Vertex>& vertices, unsigned address = kVertices) {
    Store(address, vertices.data(), vertices.size() * sizeof(Vertex));
    DrawStored(writer, static_cast<unsigned>(vertices.size()), address);
}

inline void AddOutputs(ShaderBuilder& builder) {
    builder.AddOutput(0, 0, 0xF);
    builder.AddOutput(2, 1, 0xF);
    builder.AddOutput(3, 2, 0x3);
}

inline void LoadProgram(CommandWriter& writer, const ShaderBuilder& builder) {
    const std::vector<unsigned char> file = builder.Build();
    CHECK(writer.LoadVertexProgram(file.data(), file.size(), 0));
}

// Hands on what the vertices have.
inline void LoadPlainProgram(CommandWriter& writer) {
    ShaderBuilder builder;
    AddOutputs(builder);
    for (int i = 0; i < 3; i++) {
        builder.Add(kMove, Output(i), Input(i));
    }
    builder.AddFlow(kEnd);
    LoadProgram(writer, builder);
}

inline constexpr unsigned kFillColor = 0x336699FF; // red in the highest byte
inline constexpr Pixel kBackground = {0x33, 0x66, 0x99, 0xFF};

inline void Fill(unsigned color = kFillColor, unsigned depth = 0x00FFFFFF, int count = kSize * kSize) {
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
inline Picture RunProgram(const std::function<void(ShaderBuilder&)>& add,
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

inline void SetConstant(ShaderBuilder& builder, int number, float x, float y, float z, float w) {
    builder.SetConstant(number, GetFloat24(x), GetFloat24(y), GetFloat24(z), GetFloat24(w));
}
