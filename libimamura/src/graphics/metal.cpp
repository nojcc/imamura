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

// Past the last constant there are only zeros.
static float4 GetConstant(constant VertexData& data, int index, int offset) {
    const uint number = uint(index) + uint(offset);
    return number < 96 ? data.constants[number] : float4(0);
}
)";

// Has the parts of PixelData in the same order. Metal's vectors of three have gaps, so there are none in it.
constexpr char kPixelStart[] = R"(
struct Stage {
    uint sources;
    uint operands;
    uint operations;
    uint color; // its constant one
    uint scales;
};

struct LightTable {
    uint isOn;
    uint isOneSided;
    uint input;
    float scale;
};

struct Light {
    float highlights[2][3];
    float diffuse[3];
    float ambient[3];
    float place[3];
    uint number;
    uint isDirectional;
    uint isTwoSided;
    uint narrowsHighlights[2];
    uint hasDistance;
    float distanceBias;
    float distanceScale;
};

struct PixelData {
    Stage stages[6];
    uint bufferUpdates;
    uint bufferColor;
    uint coordinates[3];
    float levelBiases[3];
    uint alphaCompare;
    uint alphaReference;
    // The lighting
    uint lightCount;
    Light lights[8];
    LightTable tables[7]; // two highlights, a gap, Fresnel, and the reflection of blue, green and red
    float ambient[3];
    uint hasBumpMap;
    uint bumpTexture;
    uint readsBumpDepth;
    uint hidesHighlights;
    uint setsAlphas[2];
    // The fog
    uint isFogOn;
    float fogColor[3];
    // Where the tables start in the buffer with all of them
    uint lightTables[24];
    uint fogTable;
};

struct PixelInput {
    float4 position [[position]];
    float4 color [[user(color)]];
    float2 coordinates0 [[user(coordinates0)]];
    float2 coordinates1 [[user(coordinates1)]];
    float2 coordinates2 [[user(coordinates2)]];
    float4 rotation [[user(rotation)]];
    float3 view [[user(view)]];
};

static float3 GetVector(constant float* parts) {
    return float3(parts[0], parts[1], parts[2]);
}

// Turns a direction by four numbers that need not have the length 1.
static float3 Rotate(float4 rotation, float3 direction) {
    const float size = dot(rotation, rotation);
    const float3 side = cross(rotation.xyz, direction);
    return size > 0 ? direction + 2 / size * (rotation.w * side + cross(rotation.xyz, side)) : direction;
}

// Reads a lighting table between two entries. With both signs, the places for 0 to 1 come first and those for -1 to 0
// after them.
static float LookUp(const device uint* table, float input, bool isOneSided) {
    const float place = isOneSided ? saturate(input) * 256 : clamp(input, -1.0f, 1.0f) * 128;
    const float start = min(floor(place), isOneSided ? 255.0f : 127.0f);
    const uint entry = table[uint(int(start)) & 255];
    const float change = float(entry >> 12 & 0x7FF) / 2048;
    return float(entry & 0xFFF) / 4096 + (place - start) * (entry >> 23 & 1 ? -change : change);
}

struct Lighting {
    float4 diffuse;
    float4 highlights;
};

// How a light, a surface and a view lie to each other, as cosines
struct Angles {
    float normalHalf;
    float viewHalf;
    float normalView;
    float lightNormal;
    bool isTwoSided;
};

// A table that is missing or off leaves things as they are.
static float LookUpAngle(constant PixelData& data, const device uint* tables, uint use, Angles angles) {
    constant LightTable& table = data.tables[use];
    if (!table.isOn) {
        return 1;
    }
    float input = table.input == 0   ? angles.normalHalf
                  : table.input == 1 ? angles.viewHalf
                  : table.input == 2 ? angles.normalView
                                     : angles.lightNormal;
    if (table.isOneSided && angles.isTwoSided) {
        input = abs(input);
    }
    return table.scale * LookUp(tables + data.lightTables[use], input, table.isOneSided);
}

static Lighting AddLights(constant PixelData& data, const device uint* tables, float4 rotation, float3 view,
                          float3 bump) {
    float3 direction = float3(0, 0, 1);
    if (data.hasBumpMap) {
        direction = bump * 2 - 1;
        if (!data.readsBumpDepth) {
            direction.z = sqrt(max(1 - dot(direction.xy, direction.xy), 0.0f));
        }
    }
    const float3 normal = Rotate(rotation, direction);
    const float3 toEye = dot(view, view) > 0 ? normalize(view) : float3(0, 0, 1);
    float3 diffuse = GetVector(data.ambient);
    float3 highlights = float3(0);
    float fresnel = 1;
    for (uint i = 0; i < data.lightCount; i++) {
        constant Light& light = data.lights[i];
        // The view goes from the surface to the eye, which is at 0.
        const float3 path = GetVector(light.place) + (light.isDirectional ? float3(0) : view);
        const float distance = length(path);
        const float3 toLight = distance > 0 ? path / distance : float3(0);
        const float3 sum = toLight + toEye;
        const float3 middle = dot(sum, sum) > 0 ? normalize(sum) : float3(0);
        const Angles angles = {dot(normal, middle), dot(toEye, middle), dot(normal, toEye), dot(toLight, normal),
                               light.isTwoSided != 0};
        const float facing = light.isTwoSided ? abs(angles.lightNormal) : max(angles.lightNormal, 0.0f);
        const float reach = light.hasDistance ? LookUp(tables + data.lightTables[16 + light.number],
                                                       light.distanceBias + light.distanceScale * distance, true)
                                              : 1;
        diffuse += reach * (GetVector(light.ambient) + facing * GetVector(light.diffuse));
        if (facing > 0 || !data.hidesHighlights) {
            const float first = LookUpAngle(data, tables, 0, angles) * (light.narrowsHighlights[0] ? facing : 1);
            const float second = LookUpAngle(data, tables, 1, angles) * (light.narrowsHighlights[1] ? facing : 1);
            const float3 reflection = float3(LookUpAngle(data, tables, 6, angles), LookUpAngle(data, tables, 5, angles),
                                             LookUpAngle(data, tables, 4, angles));
            highlights += reach * (first * GetVector(light.highlights[0]) +
                                   second * reflection * GetVector(light.highlights[1]));
        }
        if (i == 0) {
            fresnel = LookUpAngle(data, tables, 3, angles);
        }
    }
    return {saturate(float4(diffuse, data.setsAlphas[0] ? fresnel : 1)),
            saturate(float4(highlights, data.setsAlphas[1] ? fresnel : 1))};
}

// What a stage can work with. These are no array with a place for each number: with that, Apple's compiler at times took
// the alpha of an earlier draw to discard pixels by.
struct Sources {
    float4 color;
    float4 diffuse;
    float4 highlights;
    float4 textures[3];
    float4 buffer;
    float4 constantColor;
    float4 previous;
};

static float4 GetSource(thread const Sources& sources, uint number) {
    switch (number) {
        case 0: return sources.color;
        case 1: return sources.diffuse;
        case 2: return sources.highlights;
        case 3: return sources.textures[0];
        case 4: return sources.textures[1];
        case 5: return sources.textures[2];
        case 13: return sources.buffer;
        case 14: return sources.constantColor;
        case 15: return sources.previous;
        default: return float4(0);
    }
}

// An odd number is one minus the same as the number before it.
static float3 GetColorOperand(float4 source, uint operand) {
    const uint kind = operand >> 1;
    const float3 value = kind == 1   ? source.aaa
                         : kind == 2 ? source.rrr
                         : kind == 4 ? source.ggg
                         : kind == 6 ? source.bbb
                                     : source.rgb;
    return operand & 1 ? 1 - value : value;
}

static float GetAlphaOperand(float4 source, uint operand) {
    const uint kind = operand >> 1;
    const float value = kind == 1 ? source.r : kind == 2 ? source.g : kind == 3 ? source.b : source.a;
    return operand & 1 ? 1 - value : value;
}

static float4 Combine(uint operation, float4 a, float4 b, float4 c) {
    switch (operation) {
        case 1: return a * b;
        case 2: return a + b;
        case 3: return a + b - 0.5f;
        case 4: return mix(b, a, c);
        case 5: return a - b;
        case 6: case 7: return float4(4 * dot(a.rgb - 0.5f, b.rgb - 0.5f));
        case 8: return a * b + c;
        case 9: return (a + b) * c;
        default: return a;
    }
}

static bool Passes(uint compare, uint value, uint reference) {
    switch (compare) {
        case 0: return false;
        case 2: return value == reference;
        case 3: return value != reference;
        case 4: return value < reference;
        case 5: return value <= reference;
        case 6: return value > reference;
        case 7: return value >= reference;
        default: return true;
    }
}

)";

constexpr char kPixelMain[] = R"((PixelInput input [[stage_in]], constant PixelData& data [[buffer(0)]],
                           const device uint* tables [[buffer(1)]],
                           array<texture2d<float>, 3> textures [[texture(0)]],
                           array<sampler, 3> samplers [[sampler(0)]]) {
    Sources sources = {};
    sources.color = saturate(input.color);
    for (uint i = 0; i < 3; i++) {
        // The chip's textures start at the bottom.
        const uint number = data.coordinates[i];
        const float2 place = number == 0   ? input.coordinates0
                             : number == 1 ? input.coordinates1
                                           : input.coordinates2;
        sources.textures[i] = textures[i].sample(samplers[i], float2(place.x, 1 - place.y), bias(data.levelBiases[i]));
    }
    if (data.lightCount > 0) {
        const float3 bump = GetSource(sources, 3 + data.bumpTexture).rgb;
        const Lighting lighting = AddLights(data, tables, input.rotation, input.view, bump);
        sources.diffuse = lighting.diffuse;
        sources.highlights = lighting.highlights;
    }
    sources.previous = sources.color; // what the first stage gets in place of an earlier one's result
    float4 next = unpack_unorm4x8_to_float(data.bufferColor); // the buffer, one stage ahead
    sources.buffer = next;
    for (uint i = 0; i < 6; i++) {
        constant Stage& stage = data.stages[i];
        sources.constantColor = unpack_unorm4x8_to_float(stage.color);
        float4 values[3];
        for (uint j = 0; j < 3; j++) {
            const uint shift = 4 * j;
            const float4 forColor = GetSource(sources, stage.sources >> shift & 15);
            const float4 forAlpha = GetSource(sources, stage.sources >> (16 + shift) & 15);
            values[j] = float4(GetColorOperand(forColor, stage.operands >> shift & 15),
                               GetAlphaOperand(forAlpha, stage.operands >> (12 + shift) & 7));
        }
        const uint operation = stage.operations & 15;
        const float4 color = Combine(operation, values[0], values[1], values[2]);
        const float4 alpha =
            operation == 7 ? color : Combine(stage.operations >> 16 & 15, values[0], values[1], values[2]);
        // The next stage still gets the buffer as it was before this one.
        sources.buffer = next;
        sources.previous = saturate(float4(color.rgb * float(1u << (stage.scales & 3)),
                                           alpha.a * float(1u << (stage.scales >> 16 & 3))));
        if (i < 4 && data.bufferUpdates >> i & 1) {
            next.rgb = sources.previous.rgb;
        }
        if (i < 4 && data.bufferUpdates >> (4 + i) & 1) {
            next.a = sources.previous.a;
        }
    }
    float4 color = sources.previous;
    if (!Passes(data.alphaCompare, uint(color.a * 255 + 0.5f), data.alphaReference)) {
        discard_fragment();
    }
    if (data.isFogOn) {
        const float place = saturate(input.position.z) * 128;
        const float start = min(floor(place), 127.0f);
        const uint entry = tables[data.fogTable + uint(start)];
        const float change = float(int(entry << 19) >> 19); // 13 bits with a sign
        const float left = saturate((float(entry >> 13 & 0x7FF) + (place - start) * change) / 2048);
        color.rgb = mix(GetVector(data.fogColor) / 255, color.rgb, left);
    }
    return color;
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
    output.color = float4(parts[8], parts[9], parts[10], parts[11]);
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
            // Of a number and something that is none, both give the number.
            case Operation::kMaximum: value = "precise::fmax(" + a + ", " + b + ")"; break;
            case Operation::kMinimum: value = "precise::fmin(" + a + ", " + b + ")"; break;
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

std::string WriteMetalPixelProgram() {
    return std::string(kStart) + kPixelStart + "fragment float4 " + kMetalPixelFunction + kPixelMain;
}

} // namespace Imamura::Graphics
