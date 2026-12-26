// What a draw's registers and vertices are turned into, before anything is drawn.
#include "graphics/settings.h"
#include "graphics/vertices.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string_view>
#include <vector>

#include "imamura/commands.h"
#include "test.h"

using namespace Imamura;
using namespace Imamura::Graphics;

const unsigned kData = kMainMemory + 0x10000;

template <typename T, std::size_t N> static void Store(unsigned address, const T (&values)[N]) {
    void* memory = GetGraphicsMemory(address, sizeof(values));
    CHECK(memory);
    std::memcpy(memory, values, sizeof(values));
}

// A state that needs nothing the library does not have
static State MakeState() {
    State state;
    auto& registers = state.registers;
    registers[kDepthKind] = 1;
    registers[kLogicOperation] = 3;
    for (unsigned stage : {kStage0, kStage1, kStage2, kStage3, kStage4, kStage5}) {
        registers[stage] = 0x000F000F;
    }
    return state;
}

static bool IsMissing(const State& state, const char* feature) {
    Settings settings;
    const std::vector<const char*> missing = ReadSettings(state, &settings);
    CHECK(missing.size() == 1);
    return std::strstr(missing[0], feature) != nullptr;
}

static void Pictures() {
    State state = MakeState();
    auto& registers = state.registers;
    registers[kColorAddress] = 0x18000000 / 8;
    registers[kDepthAddress] = 0x18100000 / 8;
    registers[kPictureSize] = 480 | 399 << 12 | 1 << 24;
    registers[kDepthFormat] = 3;
    registers[kViewportHalfWidth] = GetFloat24(240);
    registers[kViewportHalfWidth + 2] = GetFloat24(200);
    registers[kViewportCorner] = (0x400 - 8) | 16 << 16;
    registers[kDepthScale] = GetFloat24(-1);
    registers[kDepthOffset] = GetFloat24(0.25f);
    registers[kCulling] = 2;
    registers[kClipping] = 1;
    registers[kClipping + 4] = GetFloat24(3);
    Settings settings;
    CHECK(ReadSettings(state, &settings).empty());
    CHECK(settings.colorAddress == 0x18000000 && settings.depthAddress == 0x18100000);
    CHECK(settings.width == 480 && settings.height == 400 && settings.hasStencil);
    CHECK(settings.viewportX == -8 && settings.viewportY == 16);
    CHECK(settings.viewportWidth == 480 && settings.viewportHeight == 400);
    CHECK(settings.scissorX == 0 && settings.scissorWidth == 480 && settings.scissorHeight == 400);
    CHECK(settings.depthScale == -1 && settings.depthOffset == 0.25f);
    CHECK(settings.culling == Culling::kClockwise);
    CHECK((settings.hasClippingPlane && settings.clippingPlane == Vector{0, 0, 0, 3}));

    registers[kScissor] = 3;
    registers[kScissor + 1] = 10 | 20 << 16;
    registers[kScissor + 2] = 29 | 1000 << 16;
    CHECK(ReadSettings(state, &settings).empty());
    CHECK(settings.scissorX == 10 && settings.scissorY == 20);
    CHECK(settings.scissorWidth == 20 && settings.scissorHeight == 380);
}

static void Textures() {
    State state = MakeState();
    auto& registers = state.registers;
    registers[kTexturesOn] = 0b101 | 1 << 13;
    registers[kTexture0 + 1] = 64 << 16 | 32;
    registers[kTexture0 + 2] = 1 << 1 | 2 << 12 | 3 << 8;
    registers[kTexture0 + 3] = 0x1E00 | 3 << 16 | 1 << 24; // 2 levels larger, levels 1 to 3
    registers[kTexture0 + 4] = kData / 8;
    registers[kTexture0Format] = 12;
    registers[kStage0] = 0x00050003;
    Settings settings;
    CHECK(ReadSettings(state, &settings).empty());
    const TextureSettings& first = settings.textures[0];
    CHECK(first.isOn && !settings.textures[1].isOn && settings.textures[2].isOn);
    CHECK(first.width == 64 && first.height == 32 && first.address == kData && first.format == 12);
    CHECK(first.isSmoothLarger && !first.isSmoothSmaller && !first.blendsLevels);
    CHECK(first.wrapX == Wrap::kRepeat && first.wrapY == Wrap::kMirror);
    CHECK(first.levels == 4 && first.firstLevel == 1 && first.levelBias == -2);
    CHECK(first.coordinates == 0 && settings.textures[2].coordinates == 1);
    registers[kStage0] = 0x000F0003; // no stage uses the third one any more
    CHECK(ReadSettings(state, &settings).empty());
    CHECK(settings.textures[0].isOn && !settings.textures[2].isOn);
}

static bool IsColor(const float (&color)[3], int red, int green, int blue) {
    return color[0] == static_cast<float>(red) / 255 && color[1] == static_cast<float>(green) / 255 &&
           color[2] == static_cast<float>(blue) / 255;
}

static void Lighting() {
    State state = MakeState();
    auto& registers = state.registers;
    registers[kStage0] = 0x000F0001;
    registers[kPixelLighting] = 1;
    registers[kAmbientLight] = 1 << 20 | 2 << 10 | 3;
    registers[kLightCount] = 1;
    registers[kLightOrder] = 0x57;
    registers[kLighting] = 0b01 << 2 | 4 << 4 | 1 << 22 | 1 << 27 | 1 << 28 | 1 << 30;
    registers[kLightingOff] = 0xFF << 8 | 1 << 17 | 1 << 21 | 1u << 31;
    registers[kLightTableSigns] = 1 << 1 | 1 << 25;
    registers[kLightTableInputs] = 2 | 4 << 8 | 3 << 24;
    registers[kLightTableScales] = 7 | 3 << 24;
    const unsigned light[] = {10 << 20 | 20 << 10 | 30, 40 << 20, 255 << 10, 7,
                              GetFloat16(1.5f) | GetFloat16(-2) << 16, GetFloat16(0.25f), 0, 0, 0,
                              0b0110, GetFloat20(-0.5f), GetFloat20(3)};
    std::copy(std::begin(light), std::end(light), &registers[kLight0 + 0x50]);
    registers[kLight0 + 0x79] = 0b1001;

    Settings settings;
    CHECK(ReadSettings(state, &settings).empty());
    const LightingSettings& lighting = settings.lighting;
    CHECK(lighting.lightCount == 2 && IsColor(lighting.ambient, 1, 2, 3));
    CHECK(lighting.hasBumpMap && lighting.bumpTexture == 1 && lighting.readsBumpDepth && lighting.hidesHighlights);
    CHECK(lighting.setsAlphas[0] && !lighting.setsAlphas[1]);
    const LightTableSettings& first = lighting.tables[kHighlight0];
    CHECK(first.isOn && !first.isOneSided && first.input == 2 && first.scale == 0.5f);
    CHECK(!lighting.tables[kHighlight1].isOn);
    CHECK(lighting.tables[kSpot].isOn && lighting.tables[kSpot].isOneSided && lighting.tables[kSpot].input == 4);
    CHECK(!lighting.tables[kFresnel].isOn); // this kind of lighting does not have it
    CHECK(lighting.tables[kReflectBlue].isOn && !lighting.tables[kReflectGreen].isOn);
    const LightTableSettings& red = lighting.tables[kReflectRed];
    CHECK(red.isOn && !red.isOneSided && red.input == 3 && red.scale == 8);

    const LightSettings& seventh = lighting.lights[0];
    CHECK(seventh.number == 7 && seventh.isDirectional && !seventh.isTwoSided);
    CHECK(!seventh.hasDistance && !seventh.narrowsHighlights[0] && seventh.narrowsHighlights[1]);
    const LightSettings& fifth = lighting.lights[1];
    CHECK(fifth.number == 5 && !fifth.isDirectional && fifth.isTwoSided && fifth.hasDistance);
    CHECK(fifth.narrowsHighlights[0] && !fifth.narrowsHighlights[1]);
    CHECK(IsColor(fifth.highlights[0], 10, 20, 30) && IsColor(fifth.highlights[1], 40, 0, 0));
    CHECK(IsColor(fifth.diffuse, 0, 255, 0) && IsColor(fifth.ambient, 0, 0, 7));
    CHECK(fifth.place[0] == 1.5f && fifth.place[1] == -2 && fifth.place[2] == 0.25f);
    CHECK(fifth.distanceBias == -0.5f && fifth.distanceScale == 3);

    // One of the two that are on has a cone.
    registers[kLightingOff] &= ~(1u << 9);
    CHECK(ReadSettings(state, &settings).empty());
    registers[kLightingOff] &= ~(1u << 13);
    const std::vector<const char*> missing = ReadSettings(state, &settings);
    CHECK(missing.size() == 1 && std::string_view(missing[0]) == "spotlights");
    registers[kLightingOff] |= 1u << 13;

    // A texture that only the lighting uses is on.
    registers[kTexturesOn] = 0b011;
    CHECK(ReadSettings(state, &settings).empty());
    CHECK(!settings.textures[0].isOn && settings.textures[1].isOn);

    // Either register turns the lighting off, and so does a draw that does not use it.
    registers[kPixelLightingOff] = 1;
    CHECK(ReadSettings(state, &settings).empty() && settings.lighting.lightCount == 0);
    CHECK(!settings.textures[1].isOn);
    registers[kPixelLightingOff] = 0;
    registers[kStage0] = 0x000F000F;
    CHECK(ReadSettings(state, &settings).empty() && settings.lighting.lightCount == 0);
}

static void Fog() {
    State state = MakeState();
    state.registers[kFogColor] = 1 | 2 << 8 | 3 << 16;
    Settings settings;
    CHECK(ReadSettings(state, &settings).empty() && !settings.fog.isOn);
    state.registers[kStageBuffer] = 5;
    CHECK(ReadSettings(state, &settings).empty() && settings.fog.isOn);
    CHECK(settings.fog.color[0] == 1 && settings.fog.color[1] == 2 && settings.fog.color[2] == 3);
    state.registers[kStageBuffer] = 5 | 1 << 16;
    CHECK(ReadSettings(state, &settings).size() == 1);
}

static void Tests() {
    State state = MakeState();
    auto& registers = state.registers;
    Settings settings;
    CHECK(ReadSettings(state, &settings).empty());
    CHECK(settings.alphaCompare == Compare::kAlways && settings.depthCompare == Compare::kAlways);
    CHECK(!settings.isBlending && !settings.hasStencilTest);

    registers[kAlphaTest] = 1 | 6 << 4 | 128 << 8;
    registers[kDepthTest] = 1 | 4 << 4 | 0b0111 << 8 | 1 << 12;
    registers[kStencilTest] = 1 | 2 << 4 | 0xF0 << 8 | 0x12 << 16 | 0xFFu << 24;
    registers[kStencilOperations] = 1 | 2 << 4 | 5 << 8;
    registers[kColorOperation] = 1 << 8;
    registers[kLogicOperation] = 0; // not used while blending
    registers[kBlending] = 1 | 4 << 8 | 6 << 16 | 7 << 20 | 1 << 24 | 0u << 28;
    registers[kBlendColor] = 0x11223344;
    CHECK(ReadSettings(state, &settings).empty());
    CHECK(settings.alphaCompare == Compare::kGreater && settings.alphaReference == 128);
    CHECK(settings.depthCompare == Compare::kLess);
    CHECK(!settings.writesDepth && settings.colorWrites == 0); // both pictures are only read
    CHECK(!settings.hasStencilTest);                           // the depth has none
    registers[kColorWrite] = 0xF;
    registers[kDepthWrite] = 3;
    registers[kDepthFormat] = 3;
    CHECK(ReadSettings(state, &settings).empty());
    CHECK(settings.writesDepth && settings.colorWrites == 0b0111);
    CHECK(settings.hasStencilTest && settings.stencilCompare == Compare::kEqual);
    CHECK(settings.stencilWriteMask == 0xF0 && settings.stencilReference == 0x12 && settings.stencilReadMask == 0xFF);
    CHECK(settings.stencilFails == StencilOperation::kZero && settings.depthFails == StencilOperation::kReplace);
    CHECK(settings.bothPass == StencilOperation::kInvert);
    CHECK(settings.isBlending && settings.blendColor == 0x11223344);
    CHECK(settings.colorBlending.operation == BlendOperation::kSubtract);
    CHECK(settings.colorBlending.source == BlendFactor::kSourceAlpha);
    CHECK(settings.colorBlending.target == BlendFactor::kOneMinusSourceAlpha);
    CHECK(settings.alphaBlending.operation == BlendOperation::kMaximum);
    CHECK(settings.alphaBlending.source == BlendFactor::kOne && settings.alphaBlending.target == BlendFactor::kZero);

    // A draw needs the depth when it does one of three things with it.
    const auto usesDepth = [&](unsigned depthTest, unsigned stencilTest) {
        registers[kDepthTest] = depthTest;
        registers[kStencilTest] = stencilTest;
        return ReadSettings(state, &settings).empty() && settings.usesDepth;
    };
    CHECK(usesDepth(1 | 4 << 4, 0) && usesDepth(1 << 12, 0) && usesDepth(0, 1));
    CHECK(!usesDepth(1 | 1 << 4 | 0xF << 8, 0) && !usesDepth(4 << 4, 1 << 4));
    registers[kDepthWrite] = 0;
    CHECK(!usesDepth(1 << 12, 0));
}

static void Missing() {
    State plain = MakeState();
    plain.registers[kPixelLighting] = 1;
    plain.registers[kLighting] = 1; // with shadows, which are missing
    plain.registers[kLightingOff] = 0xFF << 8;
    const auto with = [&](unsigned id, unsigned value) {
        State state = plain;
        state.registers[id] = value;
        return state;
    };
    CHECK(IsMissing(with(kStageBuffer, 7), "gas"));
    CHECK(IsMissing(with(kDepthKind, 0), "depth times w"));
    CHECK(IsMissing(with(kGeometryStage, 2), "geometry"));
    CHECK(IsMissing(with(kColorOperation, 3), "shadow"));
    CHECK(IsMissing(with(kLogicOperation, 6), "logic"));
    CHECK(IsMissing(with(kColorFormat, 2 << 16), "RGBA8"));
    CHECK(IsMissing(with(kScissor, 1), "scissor"));
    CHECK(IsMissing(with(kStage3, 0x000F0001), "lighting"));
    CHECK(IsMissing(with(kStage3, 0x0002000F), "lighting"));
    CHECK(IsMissing(with(kStage3, 0x000F0006), "procedural"));
    // A source counts only when the operation uses it: replacing takes one, multiplying two, interpolating three.
    Settings settings;
    State state = with(kStage3, 0x000F011F);
    CHECK(ReadSettings(state, &settings).empty());
    state.registers[kStage3 + 2] = 1;
    CHECK(IsMissing(state, "lighting"));
    state.registers[kStage3] = 0x000F01FF;
    CHECK(ReadSettings(state, &settings).empty());
    state.registers[kStage3 + 2] = 4;
    CHECK(IsMissing(state, "lighting"));

    state = with(kStage0, 0x000F0001);
    state.registers[kLighting] = 2 << 28;
    CHECK(IsMissing(state, "tangents"));
    state.registers[kLighting] = 8 << 4;
    state.registers[kLightTableInputs] = 5;
    CHECK(IsMissing(state, "tangents"));
    state.registers[kLightingOff] |= 1 << 16; // and the table is off
    CHECK(ReadSettings(state, &settings).empty());

    state = with(kStage0, 0x000F0003);
    state.registers[kTexturesOn] = 1;
    state.registers[kTexture0 + 2] = 1 << 12;
    CHECK(IsMissing(state, "borders"));
    state.registers[kTexture0 + 2] = 1 << 28;
    CHECK(IsMissing(state, "cube"));
}

// Three attributes with arrays, two of which lie in the same memory, and one fixed. Attribute 1 has the third array.
static State MakeVertices() {
    State state;
    auto& registers = state.registers;
    registers[kVertexBase] = kMainMemory / 8;
    // 0: three signed bytes, 1: two of 16 bits, 2: one float, 3: fixed
    registers[kVertexBase + 1] = (0 | 2 << 2) | (2 | 1 << 2) << 4 | (3 | 0 << 2) << 8;
    registers[kVertexBase + 2] = 1 << (16 + 3) | 3u << 28;
    registers[kVertexArray0] = kData - kMainMemory;
    registers[kVertexArray0 + 1] = 0;
    registers[kVertexArray0 + 2] = 12 << 16 | 1u << 28;
    registers[kVertexArray0 + 3] = kData - kMainMemory + 0x1000;
    registers[kVertexArray0 + 4] = 2;
    registers[kVertexArray0 + 5] = 4 << 16 | 1u << 28;
    registers[kVertexArray0 + 6] = kData - kMainMemory + 8;
    registers[kVertexArray0 + 7] = 1;
    registers[kVertexArray0 + 8] = 12 << 16 | 1u << 28;
    registers[kInputCount] = 3;
    registers[kInputMap] = 5 | 1 << 4 | 0 << 8 | 7 << 12;
    state.fixedAttributes[3] = {9, 8, 7, 6};

    unsigned char bytes[12 * 6] = {};
    float floats[6];
    for (int i = 0; i < 6; i++) {
        const std::int16_t numbers[2] = {static_cast<std::int16_t>(-300 * i), static_cast<std::int16_t>(i)};
        bytes[12 * i] = static_cast<unsigned char>(i);
        bytes[12 * i + 1] = static_cast<unsigned char>(-i);
        bytes[12 * i + 2] = 127;
        std::memcpy(&bytes[12 * i + 8], numbers, 4);
        floats[i] = 0.5f * static_cast<float>(i);
    }
    Store(kData, bytes);
    Store(kData + 0x1000, floats);
    return state;
}

static void CheckVertex(const Vertices& vertices, int index, float i) {
    CHECK(vertices.inputs == (1u << 0 | 1u << 1 | 1u << 5 | 1u << 7));
    const Vector* values = &vertices.values[static_cast<std::size_t>(index) * 4];
    CHECK((values[0] == Vector{0.5f * i, 0, 0, 1}));
    CHECK((values[1] == Vector{-300 * i, i, 0, 1}));
    CHECK((values[2] == Vector{i, -i, 127, 1}));
    CHECK((values[3] == Vector{9, 8, 7, 6}));
}

static void VertexKinds() {
    State state = MakeVertices();
    auto& registers = state.registers;
    registers[kVertexCount] = 3;
    registers[kFirstVertex] = 2;
    Vertices vertices;
    std::string error;
    CHECK(ReadVertices(state, false, &vertices, &error));
    CHECK(vertices.count == 3 && vertices.values.size() == 12);
    CHECK((vertices.indices == std::vector<unsigned>{0, 1, 2}));
    for (int i = 0; i < 3; i++) {
        CheckVertex(vertices, i, static_cast<float>(i + 2));
    }
    registers[kVertexCount] = 0;
    CHECK(ReadVertices(state, false, &vertices, &error));
    CHECK(vertices.count == 0 && vertices.indices.empty());
}

static void Indices() {
    State state = MakeVertices();
    auto& registers = state.registers;
    const unsigned char bytes[] = {5, 1, 3, 1, 5};
    const std::uint16_t words[] = {5, 1, 3, 1, 5};
    Store(kData + 0x2000, bytes);
    Store(kData + 0x3000, words);
    Vertices vertices;
    std::string error;
    for (unsigned offset : {0x2000u, 0x3000u | 1u << 31}) {
        registers[kIndices] = kData - kMainMemory + offset;
        registers[kVertexCount] = 5;
        registers[kTriangles] = 0;
        CHECK(ReadVertices(state, true, &vertices, &error));
        CHECK(vertices.count == 5); // from the lowest one used to the highest one
        CHECK((vertices.indices == std::vector<unsigned>{4, 0, 2}));
        CheckVertex(vertices, 0, 1);
        CheckVertex(vertices, 4, 5);
        registers[kTriangles] = 1 << 8; // a strip
        CHECK(ReadVertices(state, true, &vertices, &error));
        CHECK((vertices.indices == std::vector<unsigned>{4, 0, 2, 2, 0, 0, 2, 0, 4}));
        registers[kTriangles] = 2 << 8; // a fan
        CHECK(ReadVertices(state, true, &vertices, &error));
        CHECK((vertices.indices == std::vector<unsigned>{4, 0, 2, 4, 2, 0, 4, 0, 4}));
    }
}

static void VertexMemory() {
    State state = MakeVertices();
    auto& registers = state.registers;
    registers[kVertexCount] = 3;
    registers[kFirstVertex] = 2;
    Vertices vertices;
    std::string error;
    const auto isAt = [&](std::size_t index, unsigned offset, unsigned size) {
        return vertices.memory[index].address == kData + offset && vertices.memory[index].size == size;
    };
    // From the first byte used to the last one, for each input that has an array
    CHECK(ReadVertices(state, false, &vertices, &error));
    CHECK(vertices.memory.size() == 3);
    CHECK(isAt(0, 0x1000 + 2 * 4, 3 * 4));
    CHECK(isAt(1, 2 * 12 + 8, 2 * 12 + 4));
    CHECK(isAt(2, 2 * 12, 2 * 12 + 3));

    const std::uint16_t indices[] = {5, 1, 3};
    Store(kData + 0x2000, indices);
    registers[kIndices] = (kData - kMainMemory + 0x2000) | 1u << 31;
    CHECK(ReadVertices(state, true, &vertices, &error));
    CHECK(vertices.memory.size() == 4);
    CHECK(isAt(0, 0x2000, 6));
    CHECK(isAt(1, 0x1000 + 4, 5 * 4));
    CHECK(isAt(2, 12 + 8, 4 * 12 + 4));
    CHECK(isAt(3, 12, 4 * 12 + 3));
}

// Two draws have the same description only if they have the same vertices.
static void DescribedVertices() {
    State state = MakeVertices();
    state.registers[kVertexCount] = 3;
    state.registers[kIndices] = kData - kMainMemory + 0x2000;
    const auto isSame = [&](unsigned id, unsigned value, bool isIndexed = false) {
        State changed = state;
        CHECK(changed.registers[id] != value);
        changed.registers[id] = value;
        return DescribeVertices(changed, isIndexed) == DescribeVertices(state, isIndexed);
    };
    const auto& registers = state.registers;
    for (bool isIndexed : {false, true}) {
        CHECK(!isSame(kVertexCount, 6, isIndexed));
        CHECK(!isSame(kTriangles, 1 << 8, isIndexed));
        CHECK(!isSame(kVertexBase, kMainMemory / 8 + 2, isIndexed));
        CHECK(!isSame(kVertexBase + 1, registers[kVertexBase + 1] ^ 1, isIndexed)); // unsigned bytes
        CHECK(!isSame(kVertexBase + 1, registers[kVertexBase + 1] ^ 4, isIndexed)); // four of them
        CHECK(!isSame(kVertexBase + 2, registers[kVertexBase + 2] | 1 << 16, isIndexed)); // the first one fixed
        CHECK(!isSame(kVertexBase + 2, 1 << (16 + 3) | 2u << 28, isIndexed));             // one fewer
        CHECK(!isSame(kInputCount, 2, isIndexed));
        CHECK(!isSame(kInputMap, 6 | 1 << 4 | 0 << 8 | 7 << 12, isIndexed));
        CHECK(!isSame(kVertexArray0, registers[kVertexArray0] + 12, isIndexed));
        CHECK(!isSame(kVertexArray0 + 1, 4, isIndexed)); // for another attribute
        CHECK(!isSame(kVertexArray0 + 2, 16 << 16 | 1u << 28, isIndexed));
        CHECK(isSame(kCulling, 1, isIndexed));
        CHECK(isSame(kInputMap, registers[kInputMap] | 8 << 16, isIndexed)); // more inputs than there are attributes
        CHECK(isSame(kVertexArray0 + 9, 100, isIndexed));
        State changed = state;
        changed.fixedAttributes[4] = {1, 2, 3, 4};
        CHECK(DescribeVertices(changed, isIndexed) == DescribeVertices(state, isIndexed));
        changed.fixedAttributes[3][3] = 5;
        CHECK(DescribeVertices(changed, isIndexed) != DescribeVertices(state, isIndexed));
    }
    CHECK(DescribeVertices(state, true) != DescribeVertices(state, false));
    CHECK(!isSame(kFirstVertex, 1) && isSame(kFirstVertex, 1, true));
    CHECK(isSame(kIndices, registers[kIndices] + 2) && !isSame(kIndices, registers[kIndices] + 2, true));
    CHECK(!isSame(kIndices, registers[kIndices] | 1u << 31, true));
}

static void Separate() {
    Vertices vertices;
    vertices.inputs = 0b101;
    vertices.count = 4;
    vertices.values = {{0}, {1}, {10}, {11}, {20}, {21}, {30}, {31}};
    vertices.indices = {3, 0, 1, 1, 0, 2};
    SeparateVertices(&vertices);
    CHECK(vertices.count == 6 && (vertices.indices == std::vector<unsigned>{0, 1, 2, 3, 4, 5}));
    CHECK((vertices.values == std::vector<Vector>{{30}, {31}, {0}, {1}, {10}, {11}, {10}, {11}, {0}, {1}, {20}, {21}}));
}

static void VerticesOutside() {
    const State state = MakeVertices();
    const auto refuses = [&](unsigned id, unsigned value, bool isIndexed, const char* reason) {
        State changed = state;
        changed.registers[kVertexCount] = 3;
        changed.registers[id] = value;
        Vertices vertices;
        std::string error;
        return !ReadVertices(changed, isIndexed, &vertices, &error) && error.find(reason) != std::string::npos;
    };
    CHECK(refuses(kVertexBase, 0, false, "vertices are not in"));
    CHECK(refuses(kVertexArray0, 0xFFFFFFF, false, "vertices are not in"));
    CHECK(refuses(kFirstVertex, 0x7FFFFFFF, false, "vertices are not in"));
    CHECK(refuses(kIndices, 0xFFFFFFF, true, "indices are not in"));
    CHECK(refuses(kVertexCount, 0xFFFFFFFF, false, "too many"));
    CHECK(refuses(kVertexCount, 0xFFFFFFFF, true, "too many"));
}

// Each attribute has one array or one value, and each array one attribute. The game has nothing else.
static void RefusedArrays() {
    const State state = MakeVertices();
    const auto refuses = [&](unsigned id, unsigned value, const char* reason) {
        State changed = state;
        changed.registers[kVertexCount] = 3;
        changed.registers[id] = value;
        Vertices vertices;
        std::string error;
        return !ReadVertices(changed, false, &vertices, &error) && error.find(reason) != std::string::npos &&
               DescribeVertices(changed, false) != DescribeVertices(state, false);
    };
    CHECK(refuses(kVertexArray0 + 2, 12 << 16 | 2u << 28, "several attributes"));
    CHECK(refuses(kVertexArray0 + 2, 12 << 16 | 12u << 28, "several attributes"));
    CHECK(refuses(kVertexArray0 + 1, 12, "no attribute"));
    CHECK(refuses(kVertexArray0 + 1, 0 | 1 << 4, "no attribute"));
    CHECK(refuses(kVertexArray0 + 1, 2, "twice"));                                         // two arrays
    CHECK(refuses(kVertexBase + 2, state.registers[kVertexBase + 2] | 1 << 16, "twice")); // an array and a value
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"pictures", Pictures}, {"textures", Textures}, {"lighting", Lighting},
                              {"fog", Fog}, {"tests", Tests}, {"missing", Missing}, {"vertex_kinds", VertexKinds},
                              {"indices", Indices}, {"vertex_memory", VertexMemory},
                              {"described_vertices", DescribedVertices}, {"separate_vertices", Separate},
                              {"vertices_outside", VerticesOutside}, {"refused_arrays", RefusedArrays}};
    return RunCase(cases, argc, argv);
}
