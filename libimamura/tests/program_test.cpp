// The decoding of vertex programs, and what they look like in Metal's language. Nothing here draws.
#include "graphics/metal.h"
#include "graphics/program.h"

#include "imamura/commands.h"
#include "shader_builder.h"
#include "test.h"

using namespace Imamura;
using Graphics::Bank;
using Graphics::Compare;
using Graphics::Instruction;
using Graphics::Node;
using Graphics::NodeKind;
using Graphics::Program;
using Graphics::State;

static bool Decode(const ShaderBuilder& builder, Program* program, std::string* error) {
    const std::vector<unsigned char> file = builder.Build();
    static State& state = *new State;
    CommandWriter writer(kMainMemory, 0x10000);
    CHECK(writer.LoadVertexProgram(file.data(), file.size(), 0));
    const unsigned size = writer.Finish();
    CHECK(Graphics::RunList(&state, kMainMemory, size, [](const State&, bool) {}, error));
    return Graphics::DecodeProgram(state, state.registers[kProgramStart] & 0xFFFF, program, error);
}

static Program Decode(const ShaderBuilder& builder) {
    Program program;
    std::string error;
    CHECK(Decode(builder, &program, &error));
    CHECK(!program.functions.empty() && program.functions.back().back().kind == NodeKind::kEnd);
    return program;
}

static void Instructions() {
    ShaderBuilder builder;
    const std::pair<Operation, Graphics::Operation> twoSources[] = {
        {kAdd, Graphics::Operation::kAdd},
        {kDot3, Graphics::Operation::kDot3},
        {kDot4, Graphics::Operation::kDot4},
        {kDotHomogeneous, Graphics::Operation::kDotHomogeneous},
        {kMultiply, Graphics::Operation::kMultiply},
        {kSetGreaterEqual, Graphics::Operation::kSetGreaterEqual},
        {kSetLess, Graphics::Operation::kSetLess},
        {kMaximum, Graphics::Operation::kMaximum},
        {kMinimum, Graphics::Operation::kMinimum},
        {kDotHomogeneousInverted, Graphics::Operation::kDotHomogeneous},
        {kSetGreaterEqualInverted, Graphics::Operation::kSetGreaterEqual},
        {kSetLessInverted, Graphics::Operation::kSetLess}};
    const std::pair<Operation, Graphics::Operation> oneSource[] = {
        {kExponential, Graphics::Operation::kExponential}, {kLogarithm, Graphics::Operation::kLogarithm},
        {kFloor, Graphics::Operation::kFloor},             {kReciprocal, Graphics::Operation::kReciprocal},
        {kReciprocalRoot, Graphics::Operation::kReciprocalRoot},
        {kMoveAddress, Graphics::Operation::kMoveToAddress}, {kMove, Graphics::Operation::kMove}};
    for (const auto& [number, operation] : twoSources) {
        const bool isInverted = number >= kDotHomogeneousInverted;
        builder.Add(number, Output(3), isInverted ? Input(1) : Constant(80), isInverted ? Constant(80) : Input(1));
    }
    for (const auto& [number, operation] : oneSource) {
        builder.Add(number, Output(3), Constant(80));
    }
    builder.AddFlow(kEnd);
    const Program program = Decode(builder);
    const std::vector<Node>& nodes = program.functions.back();
    std::size_t i = 0;
    for (const auto& [number, operation] : twoSources) {
        const Instruction& instruction = nodes[i++].instruction;
        const bool isInverted = number >= kDotHomogeneousInverted;
        CHECK(instruction.operation == operation && instruction.sourceCount == 2);
        CHECK(instruction.sources[isInverted].bank == Bank::kConstant && instruction.sources[isInverted].index == 80);
        CHECK(instruction.sources[!isInverted].bank == Bank::kInput && instruction.sources[!isInverted].index == 1);
    }
    for (const auto& [number, operation] : oneSource) {
        const Instruction& instruction = nodes[i++].instruction;
        CHECK(instruction.operation == operation && instruction.sourceCount == 1);
        CHECK(instruction.sources[0].bank == Bank::kConstant && instruction.sources[0].index == 80);
    }
    CHECK(program.inputs == 1u << 1);
}

static void Registers() {
    ShaderBuilder builder;
    builder.Add(kMove, Output(2, "xz"), -Constant(95, "wzyx", 2));
    builder.AddMultiplyAdd(ToTemporary(15, "w"), Input(15, "x"), Constant(5, "yyzz", 3), -Temporary(14));
    builder.AddMultiplyAdd(ToTemporary(1), Temporary(1), Temporary(2), Constant(6, "xyzw", 1));
    builder.AddCompare(2, 5, Constant(7, "xyzw", 1), Input(0, "yx"));
    builder.AddFlow(kEnd);
    const Program program = Decode(builder);
    const std::vector<Node>& nodes = program.functions.back();

    const Instruction& move = nodes[0].instruction;
    CHECK(move.target == Bank::kOutput && move.index == 2 && move.parts == 0b0101);
    CHECK(move.sources[0].index == 95 && move.sources[0].isNegative && move.sources[0].address == 2);
    CHECK((move.sources[0].parts == std::array{3, 2, 1, 0}));

    const Instruction& first = nodes[1].instruction;
    CHECK(first.operation == Graphics::Operation::kMultiplyAdd && first.sourceCount == 3);
    CHECK(first.target == Bank::kTemporary && first.index == 15 && first.parts == 0b1000);
    CHECK(first.sources[0].bank == Bank::kInput && first.sources[0].index == 15 && first.sources[0].address == 0);
    CHECK(first.sources[1].bank == Bank::kConstant && first.sources[1].index == 5 && first.sources[1].address == 3);
    CHECK((first.sources[1].parts == std::array{1, 1, 2, 2}));
    CHECK(first.sources[2].bank == Bank::kTemporary && first.sources[2].index == 14 && first.sources[2].isNegative);

    const Instruction& second = nodes[2].instruction;
    CHECK(second.sources[1].bank == Bank::kTemporary && second.sources[1].index == 2);
    CHECK(second.sources[1].address == 0);
    CHECK(second.sources[2].bank == Bank::kConstant && second.sources[2].index == 6 && second.sources[2].address == 1);

    const Instruction& compare = nodes[3].instruction;
    CHECK(compare.operation == Graphics::Operation::kCompare);
    CHECK((compare.compares == std::array{Compare::kLess, Compare::kGreaterEqual}));
    CHECK(compare.sources[0].index == 7 && compare.sources[0].address == 1);
    CHECK((compare.sources[1].parts == std::array{1, 0, 0, 0}));
    CHECK(program.inputs == (1u << 15 | 1u << 0));
}

static void Flow() {
    ShaderBuilder builder;
    const auto addMove = [&](int output) { builder.Add(kMove, Output(output), Input(0)); };
    addMove(0);                                            // 0: a function
    addMove(1);                                            // 1
    builder.SetStart(2);
    builder.AddFlow(kCall, 0, 2);                          // 2
    builder.AddFlowNumber(kIfSwitch, 9, 5, 1);             // 3
    builder.AddFlowNumber(kCallIfSwitch, 2, 0, 2);         // 4
    addMove(2);                                            // 5: otherwise
    builder.AddFlowNumber(kLoop, 3, 8);                    // 6
    addMove(3);                                            // 7
    builder.AddFlowIf(kBreakIf, kBoth, true, false, 0);    // 8
    builder.AddFlow(kNothing);                             // 9
    builder.AddFlow(kEnd);                                 // 10
    addMove(5);                                            // never reached
    const Program program = Decode(builder);
    CHECK(program.functions.size() == 2); // one, though it is called from two places
    CHECK(program.functions[0].size() == 2 && program.functions[0][1].instruction.index == 1);

    const std::vector<Node>& nodes = program.functions[1];
    CHECK(nodes.size() == 4);
    CHECK(nodes[0].kind == NodeKind::kCall && nodes[0].number == 0);
    CHECK(nodes[1].kind == NodeKind::kIf && nodes[1].condition.isSwitch && nodes[1].condition.number == 9);
    CHECK(nodes[1].then.size() == 1 && nodes[1].then[0].kind == NodeKind::kIf);
    CHECK(nodes[1].then[0].condition.number == 2 && nodes[1].then[0].then[0].kind == NodeKind::kCall);
    CHECK(nodes[1].otherwise.size() == 1 && nodes[1].otherwise[0].instruction.index == 2);
    CHECK(nodes[2].kind == NodeKind::kLoop && nodes[2].number == 3 && nodes[2].then.size() == 2);
    const Node& leaves = nodes[2].then[1];
    CHECK(leaves.kind == NodeKind::kIf && leaves.then[0].kind == NodeKind::kBreak);
    CHECK(!leaves.condition.isSwitch && leaves.condition.test == Graphics::FlagTest::kBoth);
    CHECK((leaves.condition.flags == std::array{true, false}));
    CHECK(nodes[3].kind == NodeKind::kEnd);
}

static void JumpsForward() {
    // Two jumps that overlap, and an end that a jump goes past
    ShaderBuilder builder;
    const auto addMove = [&](int output) { builder.Add(kMove, Output(output), Input(0)); };
    builder.AddFlowNumber(kJumpIfSwitch, 0, 4);            // 0
    addMove(1);                                            // 1
    builder.AddFlowNumber(kJumpIfSwitch, 1, 6, 1);         // 2: when the switch is off
    addMove(3);                                            // 3
    addMove(4);                                            // 4
    builder.AddFlow(kEnd);                                 // 5
    addMove(6);                                            // 6
    builder.AddFlow(kEnd);                                 // 7
    Program program;
    std::string error;
    CHECK(Decode(builder, &program, &error));
    const std::vector<Node>& nodes = program.functions[0];
    const auto isPart = [&](std::size_t index, int position, std::size_t size) {
        return nodes[index].kind == NodeKind::kFrom && nodes[index].number == position &&
               nodes[index].then.size() == size;
    };
    CHECK(nodes.size() == 6);
    CHECK(nodes[0].kind == NodeKind::kIf && nodes[0].then[0].kind == NodeKind::kJump && nodes[0].then[0].number == 4);
    CHECK(!nodes[0].condition.isInverted);
    CHECK(isPart(1, 1, 2) && nodes[1].then[0].instruction.index == 1);
    CHECK(nodes[1].then[1].condition.isInverted && nodes[1].then[1].then[0].number == 6);
    CHECK(isPart(2, 3, 1) && isPart(3, 4, 2) && nodes[3].then[1].kind == NodeKind::kEnd);
    CHECK(nodes[4].instruction.index == 6 && nodes[5].kind == NodeKind::kEnd); // everything leads here
}

static bool Refuses(const ShaderBuilder& builder, const char* reason) {
    Program program;
    std::string error;
    return !Decode(builder, &program, &error) && error.find(reason) != std::string::npos;
}

template <typename Function> static ShaderBuilder Build(Function add) {
    ShaderBuilder builder;
    add(builder);
    builder.AddFlow(kEnd);
    return builder;
}

static void Refused() {
    ShaderBuilder endless;
    endless.AddFlow(kNothing);
    CHECK(Refuses(endless, "does not end"));
    for (Operation operation : {kDistance, kLight, kDistanceInverted}) {
        CHECK(Refuses(Build([&](ShaderBuilder& b) { b.Add(operation, Output(0), Input(0), Input(1)); }),
                      "instruction that is not supported, at instruction 0"));
    }
    CHECK(Refuses(Build([](ShaderBuilder& b) { b.AddFlow(kEmit); }), "not supported"));
    CHECK(Refuses(Build([](ShaderBuilder& b) { b.AddCompare(6, 0, Input(0), Input(1)); }), "not supported"));
    CHECK(Refuses(Build([](ShaderBuilder& b) { b.AddFlow(kBreak); }), "outside of one"));
    CHECK(Refuses(Build([](ShaderBuilder& b) { b.AddFlow(kCall, 0, 1); }), "calls itself"));
    CHECK(Refuses(Build([](ShaderBuilder& b) { b.AddFlow(kCall, 4000, 200); }), "outside of it"));
    CHECK(Refuses(Build([](ShaderBuilder& b) {
              b.AddFlow(kNothing);
              b.AddFlowNumber(kJumpIfSwitch, 0, 0);
          }), "jumps back or out"));
    CHECK(Refuses(Build([](ShaderBuilder& b) {
              b.AddFlowNumber(kIfSwitch, 0, 3, 0);
              b.AddFlowNumber(kJumpIfSwitch, 1, 4); // out of the branch, into what follows
              b.AddFlow(kNothing);
              b.AddFlow(kNothing);
          }), "out of something, at instruction 1"));
    CHECK(Refuses(Build([](ShaderBuilder& b) {
              b.AddFlowNumber(kJumpIfSwitch, 1, 2); // into the branch
              b.AddFlowNumber(kIfSwitch, 0, 3, 0);
              b.AddFlow(kNothing);
          }), "jump into something, at instruction 1"));
    CHECK(Refuses(Build([](ShaderBuilder& b) {
              b.AddFlowNumber(kIfSwitch, 0, 3, 0);
              b.AddFlowNumber(kIfSwitch, 1, 2, 4);
              b.AddFlow(kNothing);
          }), "crosses another"));
    CHECK(Refuses(Build([](ShaderBuilder& b) {
              b.AddFlowNumber(kIfSwitch, 0, 2, 0);
              b.AddFlowNumber(kLoop, 0, 3);
              b.AddFlow(kNothing);
          }), "crosses a branch"));
}

static bool Has(const std::string& text, const char* part) {
    return text.find(part) != std::string::npos;
}

static void Metal() {
    ShaderBuilder builder;
    builder.Add(kMultiply, ToTemporary(3, "xw"), -Constant(4, "yzwx"), Input(6));
    builder.Add(kMove, Output(2), Temporary(3));
    builder.AddFlow(kEnd);
    const Program program = Decode(builder);
    // The second output that is on is number 2. Its parts are for the position's x and w and the colour's red.
    std::string text = Graphics::WriteMetalVertexProgram(program, 0b101, {0x1F1F1F1F, 0x1F080300}, 1u << 6 | 1u << 7,
                                                         false);
    CHECK(Has(text, "s.r[3].xw = (Multiply((-data.constants[4].yzwx), s.v[6])).xw;"));
    CHECK(Has(text, "s.o[2] = s.r[3];") && Has(text, "return true;"));
    CHECK(Has(text, "float4 v6 [[attribute(6)]]") && !Has(text, "attribute(7)")); // the program does not read it
    CHECK(Has(text, "parts[0] = s.o[2].x;") && Has(text, "parts[3] = s.o[2].y;"));
    CHECK(Has(text, "parts[8] = s.o[2].z;") && !Has(text, "= s.o[0]") && !Has(text, "parts[31] ="));
    CHECK(Has(text, "vertex VertexOutput RunVertexProgram("));
    CHECK(Has(Graphics::GetMetalPixelProgram(), "fragment float4 ColorPixel("));

    // An input that the vertices do not have is 0.
    text = Graphics::WriteMetalVertexProgram(program, 0, {}, 0, false);
    CHECK(!Has(text, "stage_in"));
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"instructions", Instructions}, {"registers", Registers}, {"flow", Flow},
                              {"jumps", JumpsForward},        {"refused", Refused},     {"metal", Metal}};
    return RunCase(cases, argc, argv);
}
