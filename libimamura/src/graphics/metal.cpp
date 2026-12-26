#include "graphics/metal.h"

#include <bit>

namespace Imamura::Graphics {
namespace {

// What a program starts with. The chip's numbers keep to the rules for infinity, which Metal's compiler is free to
// ignore unless it is told not to.
constexpr char kStart[] = R"(#include <metal_stdlib>
#if __METAL_VERSION__ >= 320
#pragma METAL fp math_mode(safe)
#endif
using namespace metal;
)";

constexpr char kVertexStart[] = R"(
struct VertexData {
    float4 constants[96];
    int4 integers[4];
    uint switches;
    float depthScale;
    float depthOffset;
    uint hasClippingPlane;
    float4 clippingPlane;
    uint firstVertex;
};

struct VertexOutput {
    float4 position [[position]];
    float clip [[clip_distance]] [3];
    float4 color [[user(color)]];
    float2 coordinates0 [[user(coordinates0)]];
    float2 coordinates1 [[user(coordinates1)]];
    float2 coordinates2 [[user(coordinates2)]];
    float4 rotation [[user(rotation)]];
    float3 view [[user(view)]];
};

struct Registers {
    float4 v[16];
    float4 r[16];
    float4 o[16];
    int3 address; // x and y, and the counter of the loop
    bool2 flags;
};

// On the chip 0 times infinity is 0.
static float4 Multiply(float4 a, float4 b) {
    return select(a * b, float4(0), a == 0 || b == 0);
}

static float4 Dot3(float4 a, float4 b) {
    const float4 product = Multiply(a, b);
    return float4(product.x + product.y + product.z);
}

static float4 Dot4(float4 a, float4 b) {
    const float4 product = Multiply(a, b);
    return float4(product.x + product.y + product.z + product.w);
}
)";

const char* GetPartNames(int part) {
    constexpr const char* kNames[] = {"x", "y", "z", "w"};
    return kNames[part];
}

const char* GetSign(Compare compare) {
    switch (compare) {
        case Compare::kEqual: return "==";
        case Compare::kNotEqual: return "!=";
        case Compare::kLess: return "<";
        case Compare::kLessEqual: return "<=";
        case Compare::kGreater: return ">";
        default: return ">=";
    }
}

class Writer {
public:
    explicit Writer(const Program& program) : m_program(program) {}

    std::string Write(unsigned outputMask, const std::vector<unsigned>& outputs, unsigned inputs, bool isLit) {
        m_text = std::string(kStart) + kVertexStart;
        const unsigned used = inputs & m_program.inputs;
        if (used) {
            m_text += "\nstruct VertexInput {\n";
            for (int i = 0; i < 16; i++) {
                if (used >> i & 1) {
                    const std::string number = std::to_string(i);
                    m_text += "    float4 v" + number + " [[attribute(" + number + ")]];\n";
                }
            }
            m_text += "};\n";
        }
        // Each returns whether the whole program has ended.
        for (std::size_t i = 0; i < m_program.functions.size(); i++) {
            m_text += "\nstatic bool Run" + std::to_string(i) +
                      "(thread Registers& s, constant VertexData& data) {\n";
            AddLine(1, "int next = 0;"); // where a jump goes on
            WriteNodes(m_program.functions[i], 1);
            m_text += "    return false;\n}\n";
        }
        WriteOutputs(outputMask, outputs);
        WriteStart(inputs, used, isLit && used);
        return std::move(m_text);
    }

private:
    void AddLine(int depth, const std::string& line) {
        m_text.append(static_cast<std::size_t>(depth) * 4, ' ');
        m_text += line + "\n";
    }

    // Runs the program and sorts its outputs. What each part of one is for has a number. A part without an output is 1.
    void WriteOutputs(unsigned outputMask, const std::vector<unsigned>& outputs) {
        m_text += "\nstatic void GetParts(thread Registers& s, constant VertexData& data, thread float* parts) {\n";
        AddLine(1, "Run" + std::to_string(m_program.functions.size() - 1) + "(s, data);");
        AddLine(1, "for (int i = 0; i < 24; i++) parts[i] = 1;");
        std::size_t next = 0;
        for (int i = 0; i < 16; i++) {
            if (!(outputMask >> i & 1) || next == outputs.size()) {
                continue;
            }
            for (int part = 0; part < 4; part++) {
                const unsigned meaning = outputs[next] >> (8 * part) & 0x1F;
                if (meaning < 24) {
                    AddLine(1, "parts[" + std::to_string(meaning) + "] = s.o[" + std::to_string(i) + "]." +
                                   GetPartNames(part) + ";");
                }
            }
            next++;
        }
        m_text += "}\n";
    }

    // The vertices have a value for each of the inputs, and the program uses some of those.
    void WriteStart(unsigned inputs, unsigned used, bool isLit) {
        m_text += "\nvertex VertexOutput " + std::string(kMetalVertexFunction) + "(" +
                  (used ? "VertexInput input [[stage_in]], " : "") +
                  (isLit ? "const device float4* vertices [[buffer(1)]], uint number [[vertex_id]], " : "") +
                  "constant VertexData& data [[buffer(0)]]) {\n";
        AddLine(1, "Registers s = {};");
        for (int i = 0; i < 16; i++) {
            if (used >> i & 1) {
                AddLine(1, "s.v[" + std::to_string(i) + "] = input.v" + std::to_string(i) + ";");
            }
        }
        AddLine(1, "float parts[24];");
        AddLine(1, "GetParts(s, data, parts);");
        AddLine(1, "float4 rotation = float4(parts[4], parts[5], parts[6], parts[7]);");
        if (isLit) {
            // A rotation and its opposite are the same, but what is between them is not. The chip turns those of a
            // triangle that are nearer to the opposite of the first one's.
            AddLine(1, "const device float4* first = vertices + data.firstVertex + (number - number % 3) * " +
                           std::to_string(std::popcount(inputs)) + ";");
            AddLine(1, "Registers t = {};");
            for (int i = 0; i < 16; i++) {
                if (used >> i & 1) {
                    AddLine(1, "t.v[" + std::to_string(i) + "] = first[" +
                                   std::to_string(std::popcount(inputs & ((1u << i) - 1))) + "];");
                }
            }
            AddLine(1, "float others[24];");
            AddLine(1, "GetParts(t, data, others);");
            AddLine(1, "if (dot(rotation, float4(others[4], others[5], others[6], others[7])) < 0) rotation = -rotation;");
        }
        m_text += R"(    const float4 position = float4(parts[0], parts[1], parts[2], parts[3]);
    VertexOutput output;
    output.position = position;
    output.position.z = data.depthScale * position.z + data.depthOffset * position.w;
    output.clip[0] = -position.z;
    output.clip[1] = position.z + position.w;
    output.clip[2] = data.hasClippingPlane ? dot(data.clippingPlane, position) : 1;
    output.color = min(abs(float4(parts[8], parts[9], parts[10], parts[11])), 1);
    output.coordinates0 = float2(parts[12], parts[13]);
    output.coordinates1 = float2(parts[14], parts[15]);
    output.coordinates2 = float2(parts[22], parts[23]);
    output.rotation = rotation;
    output.view = float3(parts[18], parts[19], parts[20]);
    return output;
}
)";
    }

    void WriteNodes(const std::vector<Node>& nodes, int depth) {
        for (const Node& node : nodes) {
            const std::string number = std::to_string(node.number);
            switch (node.kind) {
                case NodeKind::kInstruction:
                    WriteInstruction(node.instruction, depth);
                    break;
                case NodeKind::kIf:
                    AddLine(depth, "if (" + GetCondition(node.condition) + ") {");
                    WriteNodes(node.then, depth + 1);
                    if (!node.otherwise.empty()) {
                        AddLine(depth, "} else {");
                        WriteNodes(node.otherwise, depth + 1);
                    }
                    AddLine(depth, "}");
                    break;
                case NodeKind::kLoop: {
                    const std::string counter = "i" + std::to_string(depth);
                    AddLine(depth, "s.address.z = data.integers[" + number + "].y;");
                    AddLine(depth, "for (int " + counter + " = 0; " + counter + " <= data.integers[" + number +
                                       "].x; " + counter + "++) {");
                    AddLine(depth + 1, "next = 0;");
                    WriteNodes(node.then, depth + 1);
                    AddLine(depth + 1, "s.address.z += data.integers[" + number + "].z;");
                    AddLine(depth, "}");
                    break;
                }
                case NodeKind::kCall:
                    AddLine(depth, "if (Run" + number + "(s, data)) return true;");
                    break;
                case NodeKind::kBreak:
                    AddLine(depth, "break;");
                    break;
                case NodeKind::kJump:
                    AddLine(depth, "next = " + number + ";");
                    break;
                case NodeKind::kFrom:
                    AddLine(depth, "if (next <= " + number + ") {");
                    WriteNodes(node.then, depth + 1);
                    AddLine(depth, "}");
                    break;
                case NodeKind::kEnd:
                    AddLine(depth, "return true;");
                    break;
            }
        }
    }

    static std::string GetCondition(const Condition& condition) {
        std::string text;
        if (condition.isSwitch) {
            text = "data.switches >> " + std::to_string(condition.number) + " & 1";
        } else {
            const std::string first = std::string(condition.flags[0] ? "" : "!") + "s.flags.x";
            const std::string second = std::string(condition.flags[1] ? "" : "!") + "s.flags.y";
            switch (condition.test) {
                case FlagTest::kEither: text = first + " || " + second; break;
                case FlagTest::kBoth: text = first + " && " + second; break;
                case FlagTest::kFirst: text = first; break;
                case FlagTest::kSecond: text = second; break;
            }
        }
        return condition.isInverted ? "!(" + text + ")" : text;
    }

    static std::string GetSource(const Source& source) {
        const std::string index = std::to_string(source.index);
        std::string text;
        if (source.bank == Bank::kInput) {
            text = "s.v[" + index + "]";
        } else if (source.bank == Bank::kTemporary) {
            text = "s.r[" + index + "]";
        } else if (source.address == 0) {
            text = "data.constants[" + index + "]";
        } else {
            // This function was removed and is to be written again. Until then Metal refuses a program that needs it.
            text = "GetConstant(data, " + index + ", s.address." + GetPartNames(source.address - 1) + ")";
        }
        if (source.parts != std::array{0, 1, 2, 3}) {
            text += ".";
            for (int part : source.parts) {
                text += GetPartNames(part);
            }
        }
        return source.isNegative ? "(-" + text + ")" : text;
    }

    void WriteInstruction(const Instruction& instruction, int depth) {
        std::string a = GetSource(instruction.sources[0]);
        const std::string b = instruction.sourceCount > 1 ? GetSource(instruction.sources[1]) : "";
        if (instruction.operation == Operation::kCompare) {
            for (int i = 0; i < 2; i++) {
                const std::string part = std::string(".") + GetPartNames(i);
                AddLine(depth, "s.flags" + part + " = " + a + part + " " + GetSign(instruction.compares[i]) + " " + b +
                                   part + ";");
            }
            return;
        }
        if (instruction.operation == Operation::kMoveToAddress) {
            for (int i = 0; i < 2; i++) {
                if (instruction.parts >> i & 1) {
                    const std::string part = std::string(".") + GetPartNames(i);
                    AddLine(depth, "s.address" + part + " = int(" + a + part + ");");
                }
            }
            return;
        }
        std::string parts;
        for (int i = 0; i < 4; i++) {
            if (instruction.parts >> i & 1) {
                parts += GetPartNames(i);
            }
        }
        if (parts.empty()) {
            return;
        }
        std::string value;
        switch (instruction.operation) {
            case Operation::kAdd: value = a + " + " + b; break;
            case Operation::kDot3: value = "Dot3(" + a + ", " + b + ")"; break;
            case Operation::kDot4: value = "Dot4(" + a + ", " + b + ")"; break;
            case Operation::kDotHomogeneous: value = "Dot4(float4(" + a + ".xyz, 1), " + b + ")"; break;
            case Operation::kExponential: value = "float4(exp2(" + a + ".x))"; break;
            case Operation::kLogarithm: value = "float4(log2(" + a + ".x))"; break;
            case Operation::kMultiply: value = "Multiply(" + a + ", " + b + ")"; break;
            case Operation::kSetGreaterEqual: value = "float4(" + a + " >= " + b + ")"; break;
            case Operation::kSetLess: value = "float4(" + a + " < " + b + ")"; break;
            case Operation::kFloor: value = "floor(" + a + ")"; break;
            case Operation::kMaximum: value = "select(" + b + ", " + a + ", " + a + " > " + b + ")"; break;
            case Operation::kMinimum: value = "select(" + b + ", " + a + ", " + a + " < " + b + ")"; break;
            case Operation::kReciprocal: value = "float4(1 / " + a + ".x)"; break;
            case Operation::kReciprocalRoot: value = "float4(rsqrt(" + a + ".x))"; break;
            case Operation::kMultiplyAdd:
                value = "Multiply(" + a + ", " + b + ") + " + GetSource(instruction.sources[2]);
                break;
            default: value = a; break;
        }
        const std::string target = std::string(instruction.target == Bank::kOutput ? "s.o[" : "s.r[") +
                                   std::to_string(instruction.index) + "]";
        if (parts == "xyzw") {
            AddLine(depth, target + " = " + value + ";");
        } else {
            AddLine(depth, target + "." + parts + " = (" + value + ")." + parts + ";");
        }
    }

    const Program& m_program;
    std::string m_text;
};

} // namespace

std::string WriteMetalVertexProgram(const Program& program, unsigned outputMask, const std::vector<unsigned>& outputs,
                                    unsigned inputs, bool isLit) {
    return Writer(program).Write(outputMask, outputs, inputs, isLit);
}

} // namespace Imamura::Graphics
