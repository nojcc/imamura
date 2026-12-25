#include "graphics/list.h"

#include <bit>
#include <cmath>
#include <limits>
#include <vector>

#include "graphics/shader_file.h"
#include "imamura/commands.h"
#include "shader_builder.h"
#include "test.h"

using namespace Imamura;
using namespace Imamura::Graphics;

const unsigned kList = kMainMemory + 0x1000;
const unsigned kRoom = 0x20000;

static void NoDraw(const State&, bool) {
    CHECK(!"a draw was not expected");
}

static void Run(State* state, unsigned size, const DrawFunction& draw = NoDraw) {
    std::string error;
    CHECK(size > 0 && size % 16 == 0);
    CHECK(RunList(state, kList, size, draw, &error));
    CHECK(error.empty());
}

static void Refuse(unsigned size, const char* reason, unsigned address = kList) {
    State state;
    std::string error;
    CHECK(!RunList(&state, address, size, NoDraw, &error));
    CHECK(error.find(reason) != std::string::npos);
}

static unsigned* GetWords(unsigned address) {
    return static_cast<unsigned*>(GetGraphicsMemory(address, 4));
}

static void Memory() {
    CHECK(GetGraphicsMemory(kMainMemory, kMainMemorySize));
    CHECK(GetGraphicsMemory(kVideoMemory, kVideoMemorySize));
    CHECK(GetGraphicsMemory(kMainMemory + kMainMemorySize, 0));
    CHECK(!GetGraphicsMemory(kMainMemory + kMainMemorySize - 3, 4));
    CHECK(!GetGraphicsMemory(kMainMemory - 1, 1));
    CHECK(!GetGraphicsMemory(kVideoMemory + 4, kVideoMemorySize));
    CHECK(!GetGraphicsMemory(kVideoMemory + 4, 0xFFFFFFFF));
    CHECK(!GetGraphicsMemory(0, 1));
    CHECK(*static_cast<unsigned char*>(GetGraphicsMemory(kMainMemory + kMainMemorySize - 1, 1)) == 0);
}

static void Registers() {
    State state;
    CommandWriter list(kList, kRoom);
    list.Write(kCulling, 0x11223344);
    list.Write(kCulling, 0xAABBCCDD, 0b0101); // the first and the third byte
    list.Write(kAlphaTest, 7);
    const unsigned values[] = {1, 2, 3, 4};
    list.WriteFollowing(kStage0, values, 4);
    list.WriteRepeated(kStage1, values, 3);
    list.Write(kBlending, 9);
    Run(&state, list.Finish());
    CHECK(state.registers[kCulling] == 0x11BB33DD);
    CHECK(state.registers[kAlphaTest] == 7);
    for (unsigned i = 0; i < 4; i++) {
        CHECK(state.registers[kStage0 + i] == i + 1);
    }
    CHECK(state.registers[kStage1] == 3 && state.registers[kStage1 + 1] == 0);
    CHECK(state.registers[kBlending] == 9);

    // The next list goes on with what this one left, and nothing after its end is run.
    CommandWriter next(kList, kRoom);
    next.Write(kAlphaTest, 8);
    next.Finish();
    next.Write(kBlending, 10);
    Run(&state, next.Finish());
    CHECK(state.registers[kAlphaTest] == 8 && state.registers[kBlending] == 9);
}

// More values than one command can hold
static void LongCommands() {
    std::vector<unsigned> values(700);
    for (unsigned i = 0; i < values.size(); i++) {
        values[i] = i * 3;
    }
    State state;
    CommandWriter list(kList, kRoom);
    list.Write(kCodeIndex, 100);
    list.WriteRepeated(kCode, values.data(), 700);
    list.WriteFollowing(0x040, values.data(), 300);
    Run(&state, list.Finish());
    for (unsigned i = 0; i < values.size(); i++) {
        CHECK(state.code[100 + i] == values[i]);
    }
    CHECK(state.registers[kCodeIndex] == 800 && state.codeVersion == 699); // one was 0 already
    CHECK(state.registers[0x040 + 256] == 256 * 3 && state.registers[0x040 + 299] == 299 * 3);
}

static void Numbers() {
    for (float value : {0.0f, 1.0f, -1.0f, 0.5f, 400.0f, -0.0078125f, 65535.0f, 1.0f / 65536}) {
        CHECK(ReadFloat24(GetFloat24(value)) == value);
    }
    CHECK(GetFloat24(1) == 0x3F0000 && GetFloat24(-2) == 0xC00000);
    CHECK(std::fabs(ReadFloat24(GetFloat24(3.14159265f)) - 3.14159265f) < 0.00005f);
    CHECK(std::isinf(ReadFloat24(GetFloat24(std::numeric_limits<float>::infinity()))));
    CHECK(ReadFloat24(GetFloat24(1e-30f)) == 0);

    State state;
    CommandWriter list(kList, kRoom);
    const float values[] = {1, 2, 3, 4, -5, 0.25f, 0, 100};
    list.WriteConstants(94, values, 2);
    list.WriteFixedAttribute(3, {8, 7, 6, 5});
    const unsigned full[] = {5u | 1u << 31, std::bit_cast<unsigned>(4.1f), std::bit_cast<unsigned>(3.1f),
                             std::bit_cast<unsigned>(2.1f), std::bit_cast<unsigned>(1.1f)}; // of 32 bits
    list.WriteFollowing(kConstantIndex, full, 5);
    Run(&state, list.Finish());
    CHECK((state.constants[94] == Vector{1, 2, 3, 4}));
    CHECK((state.constants[95] == Vector{-5, 0.25f, 0, 100}));
    CHECK((state.constants[5] == Vector{1.1f, 2.1f, 3.1f, 4.1f}));
    CHECK((state.fixedAttributes[3] == Vector{8, 7, 6, 5}));
}

// The tables of the lighting and the fog, and the numbers of 16 and 20 bits that the lights have
static void Tables() {
    for (float value : {0.0f, 1.0f, -1.0f, 0.5f, 400.0f, -0.0078125f, 1.0f / 8192}) {
        CHECK(ReadFloat16(GetFloat16(value)) == value && ReadFloat20(GetFloat20(value)) == value);
    }
    CHECK(GetFloat16(1) == 0x3C00 && GetFloat16(-2) == 0xC000 && GetFloat20(1) == 0x3F000 && GetFloat20(-2) == 0xC0000);
    CHECK(std::isinf(ReadFloat16(GetFloat16(70000))) && ReadFloat16(GetFloat16(1e-6f)) == 0);
    CHECK(ReadFloat20(GetFloat20(70000)) == 70000);

    State state;
    CommandWriter list(kList, kRoom);
    float light[kLightTableSize + 1] = {0.5f, 0.25f, 1, 1};
    light[kLightTableSize] = 0.125f;
    list.WriteLightTable(23, light);
    float fog[kFogTableSize + 1] = {0.5f, 0.25f, 1, 1};
    fog[kFogTableSize] = 0.125f;
    list.WriteFogTable(fog);
    Run(&state, list.Finish());
    const LightTable& table = state.lightTables[23];
    CHECK(table[0] == (0x800 | 512 << 12 | 1 << 23) && table[1] == (0x400 | 1536 << 12));
    CHECK(table[2] == 0xFFF && table[3] == (0xFFF | 0x7FF << 12 | 1 << 23) && table[4] == 0);
    CHECK(table[255] == 256 << 12);
    CHECK(state.fogTable[0] == (1024 << 13 | 0x1E00) && state.fogTable[1] == (512 << 13 | 1536));
    CHECK(state.fogTable[2] == 0x7FF << 13 && state.fogTable[3] == (0x7FF << 13 | 0x1800));
    CHECK(state.fogTable[127] == 256);

    // The chip goes on at the start of the same table. All eight registers for the data do the same.
    CommandWriter next(kList, kRoom);
    next.Write(kLightTableIndex, 2 << 8 | 255);
    const unsigned values[] = {1, 2, 3};
    next.WriteFollowing(kLightTable + 5, values, 3);
    next.Write(kFogTableIndex, 127);
    next.WriteFollowing(kFogTable + 5, values, 3);
    Run(&state, next.Finish());
    CHECK(state.lightTables[2][255] == 1 && state.lightTables[2][0] == 2 && state.lightTables[2][1] == 3);
    CHECK(state.lightTables[3][0] == 0);
    CHECK(state.fogTable[127] == 1 && state.fogTable[0] == 2 && state.fogTable[1] == 3);

    CommandWriter wrong(kList, kRoom);
    wrong.Write(kLightTableIndex, 24 << 8);
    wrong.Write(kLightTable, 1);
    Refuse(wrong.Finish(), "no light table 24");
}

static void Jumps() {
    // The first list runs the second one, which jumps back to the rest of the first. The game uses lists this way.
    const unsigned second = kVideoMemory + 0x100;
    const unsigned rest = kList + 0x400;
    CommandWriter first(kList, kRoom);
    first.Write(kStage0, 1);
    first.Write(kListAddress0, second / 8);
    first.Write(kListSize0, 0x100 / 8);
    first.Write(kListAddress1, rest / 8);
    first.Write(kListSize1, 0x100 / 8);
    first.Write(kJump0, 1);
    first.Write(kStage0, 2); // never run
    const unsigned size = first.Finish();
    CommandWriter middle(second, 0x100);
    middle.Write(kStage0 + 1, 3);
    middle.Write(kDrawVertices, 1);
    middle.Write(kJump1, 1);
    CHECK(middle.Finish() > 0);
    CommandWriter last(rest, 0x100);
    last.Write(kStage0 + 2, 4);
    last.Write(kDrawIndexed, 1);
    CHECK(last.Finish() > 0);

    State state;
    std::vector<bool> draws;
    Run(&state, size, [&](const State& now, bool isIndexed) {
        CHECK(now.registers[kStage0] == 1 && now.registers[kStage0 + 1] == 3);
        CHECK(now.registers[kStage0 + 2] == (isIndexed ? 4u : 0u));
        draws.push_back(isIndexed);
    });
    CHECK((draws == std::vector<bool>{false, true}));
}

static void Damaged() {
    unsigned* words = GetWords(kList);
    Refuse(16, "not in the graphics memory", 0x10000000);
    Refuse(kMainMemorySize, "not in the graphics memory");
    Refuse(16, "not in the graphics memory", kList + 4);

    words[0] = 0;
    words[1] = kStage0 | 0xFu << 16 | 3u << 20; // three more values, and room for two
    Refuse(16, "goes on after the end");
    words[1] = 0x300 | 0xFu << 16;
    Refuse(16, "no register 0x300");
    words[1] = 0x2FF | 0xFu << 16 | 1u << 20 | 1u << 31;
    Refuse(16, "no register 0x300");

    CommandWriter jump(kList, kRoom);
    jump.Write(kListAddress0, 0x1000);
    jump.Write(kListSize0, 2);
    jump.Write(kJump0, 1);
    Refuse(jump.Finish(), "a list at 0x00008000");

    CommandWriter loop(kList, kRoom);
    loop.Write(kListAddress0, kList / 8);
    loop.Write(kListSize0, 8);
    loop.Write(kJump0, 1);
    Refuse(loop.Finish(), "does not end");

    const float values[8] = {};
    CommandWriter constants(kList, kRoom);
    constants.WriteConstants(95, values, 2);
    Refuse(constants.Finish(), "no constant 96");
    CommandWriter attribute(kList, kRoom);
    attribute.WriteFixedAttribute(12, {});
    Refuse(attribute.Finish(), "no vertex attribute 12");
    CommandWriter vertices(kList, kRoom);
    vertices.WriteFixedAttribute(15, {});
    Refuse(vertices.Finish(), "gives its vertices itself");
    CommandWriter code(kList, kRoom);
    code.Write(kCodeIndex, 4095);
    code.WriteRepeated(kCode, words, 2);
    Refuse(code.Finish(), "too much code");
    CommandWriter descriptors(kList, kRoom);
    descriptors.Write(kDescriptorIndex, 128);
    descriptors.Write(kDescriptors, 1);
    Refuse(descriptors.Finish(), "too much operand descriptors");

    // Writers without enough room write nothing past it.
    words[4] = 0x5555;
    CommandWriter small(kList, 16);
    small.Write(kStage0, 1);
    small.Write(kStage0, 1);
    small.Write(kStage0, 1);
    CHECK(small.Finish() == 0 && words[4] == 0x5555);
    CommandWriter outside(0x1000, 16);
    outside.Write(kStage0, 1);
    CHECK(outside.Finish() == 0);
    CHECK(CommandWriter(kList + 8, 64).Finish() == 0);
}

static ShaderBuilder MakeProgram() {
    ShaderBuilder builder;
    builder.AddFlow(kNothing);
    builder.Add(kMove, Output(0), Input(0));
    builder.Add(kMove, Output(2), Input(1, "yzx"));
    builder.AddFlow(kEnd);
    builder.SetStart(1);
    builder.AddOutput(0, 0, 0xF);
    builder.AddOutput(3, 2, 0b0011);
    builder.AddOutput(5, 2, 0b1100);
    builder.SetConstant(93, GetFloat24(1), GetFloat24(2), GetFloat24(3), GetFloat24(-4));
    builder.SetInteger(1, 0x00030201);
    builder.SetSwitch(5);
    return builder;
}

static void ShaderFiles() {
    const std::vector<unsigned char> data = MakeProgram().Build();
    State state;
    CommandWriter list(kList, kRoom);
    CHECK(list.LoadVertexProgram(data.data(), data.size(), 0));
    Run(&state, list.Finish());
    CHECK(state.code[0] == static_cast<unsigned>(kNothing) << 26 && state.code[3] == static_cast<unsigned>(kEnd) << 26);
    CHECK(state.descriptors[0] != 0 && state.descriptors[1] != 0);
    CHECK((state.registers[kProgramStart] & 0xFFFF) == 1);
    CHECK(state.registers[kOutputMask] == 0b101 && state.registers[kOutputCount] == 2);
    CHECK(state.registers[kOutputCount + 1] == 0x03020100); // the position
    CHECK(state.registers[kOutputCount + 2] == 0x0F0E0D0C); // two pairs of coordinates
    CHECK((state.registers[kSwitches] & 0xFFFF) == 1 << 5);
    CHECK(state.registers[kIntegers + 1] == 0x00030201);
    CHECK((state.constants[93] == Vector{1, 2, 3, -4}));

    // Whatever is missing or wrong, the file is refused or read, and nothing outside it is touched.
    ShaderFile file;
    std::string error;
    for (std::size_t size = 0; size < data.size(); size++) {
        const std::vector<unsigned char> part(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(size));
        CHECK(!ReadShaderFile(part.data(), part.size(), &file, &error));
    }
    for (std::size_t i = 0; i < data.size(); i++) {
        std::vector<unsigned char> changed = data;
        changed[i] ^= 0xFF;
        ReadShaderFile(changed.data(), changed.size(), &file, &error);
    }
    CommandWriter refusing(kList, kRoom);
    CHECK(!refusing.LoadVertexProgram(data.data(), data.size(), 1));
    CHECK(!refusing.LoadVertexProgram(data.data(), data.size(), -1));
    ShaderBuilder geometry = MakeProgram();
    geometry.SetGeometry();
    const std::vector<unsigned char> other = geometry.Build();
    CHECK(!refusing.LoadVertexProgram(other.data(), other.size(), 0));
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"memory", Memory}, {"registers", Registers}, {"long_commands", LongCommands},
                              {"numbers", Numbers}, {"tables", Tables}, {"jumps", Jumps}, {"damaged", Damaged},
                              {"shader_files", ShaderFiles}};
    return RunCase(cases, argc, argv);
}
