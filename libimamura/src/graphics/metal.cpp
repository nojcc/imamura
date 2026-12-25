#include "graphics/metal.h"

#include <bit>

namespace Imamura::Graphics {
namespace {

// What both programs start with. The chip's numbers keep to the rules for infinity, which Metal's compiler is free to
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

// A constant whose number is only known now. The chip has numbers up to 127, and 1 where there are no constants.
static float4 GetConstant(constant VertexData& data, int index, int offset) {
    const int number = (index + (offset < -128 || offset > 127 ? 0 : offset)) & 127;
    return number < 96 ? data.constants[number] : float4(1);
}
)";

constexpr char kPixelProgram[] = R"(
struct Light {
    packed_float3 highlights[2];
    packed_float3 diffuse;
    packed_float3 ambient;
    packed_float3 place;
    packed_float3 spotDirection;
    uint number;
    uint isDirectional;
    uint isTwoSided;
    uint narrowsHighlights[2];
    uint hasSpot;
    uint hasDistance;
    float distanceBias;
    float distanceScale;
};

struct LightTable {
    uint isOn;
    uint isOneSided;
    uint input;
    float scale;
};

struct Lighting {
    uint lightCount;
    Light lights[8];
    LightTable tables[7]; // two for highlights, spot, Fresnel, reflected blue, green and red
    packed_float3 ambient;
    uint hasBumpMap;
    uint bumpTexture;
    uint readsBumpDepth;
    uint hidesHighlights;
    uint setsAlphas[2];
};

struct Fog {
    uint isOn;
    uint isTurned;
    packed_float3 color;
};

struct Stage {
    uint sources;
    uint operands;
    uint operations;
    uint constant_;
    uint scales;
};

struct PixelData {
    Stage stages[6];
    uint bufferUpdates;
    uint bufferColor;
    uint texturesOn;
    uint coordinates[3];
    float levelBiases[3];
    uint alphaCompare;
    uint alphaReference;
    Lighting lighting;
    Fog fog;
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

// The chip calculates with whole numbers from 0 to 255.
static int4 ToWhole(float4 color) {
    return int4(round(saturate(color) * 255));
}

static int4 Unpack(uint color) {
    return int4(color & 255, color >> 8 & 255, color >> 16 & 255, color >> 24);
}

// The colours are that of the vertices, the diffuse light and the highlights.
static int4 GetSource(uint source, uint constant_, thread const int4* colors, thread const int4* textures, int4 buffer,
                      int4 previous) {
    switch (source) {
        case 0:
        case 1:
        case 2: return colors[source];
        case 3: return textures[0];
        case 4: return textures[1];
        case 5: return textures[2];
        case 13: return buffer;
        case 14: return Unpack(constant_);
        case 15: return previous;
        default: return int4(0);
    }
}

static int3 GetColorOperand(uint operand, int4 value) {
    int3 result = value.rgb;
    switch (operand >> 1) {
        case 1: result = value.aaa; break;
        case 2: result = value.rrr; break;
        case 4: result = value.ggg; break;
        case 6: result = value.bbb; break;
    }
    return operand & 1 ? 255 - result : result;
}

static int GetAlphaOperand(uint operand, int4 value) {
    const int4 parts = value.argb;
    const int result = parts[operand >> 1 & 3];
    return operand & 1 ? 255 - result : result;
}

static int3 Combine(uint operation, int3 a, int3 b, int3 c) {
    switch (operation) {
        case 0: return a;
        case 1: return a * b / 255;
        case 2: return min(a + b, 255);
        case 3: return clamp(a + b - 128, 0, 255);
        case 4: return (a * c + b * (255 - c)) / 255;
        case 5: return max(a - b, 0);
        case 8: return min((a * b + 255 * c) / 255, 255);
        case 9: return min(a + b, 255) * c / 255;
        case 6:
        case 7: {
            const int3 parts = ((a * 2 - 255) * (b * 2 - 255) + 128) / 256;
            return int3(clamp(parts.x + parts.y + parts.z, 0, 255));
        }
        default: return int3(0);
    }
}

static bool Compares(uint compare, int a, int b) {
    switch (compare) {
        case 0: return false;
        case 1: return true;
        case 2: return a == b;
        case 3: return a != b;
        case 4: return a < b;
        case 5: return a <= b;
        case 6: return a > b;
        default: return a >= b;
    }
}

// The chip's textures have their first row at the top and their coordinates start at the bottom.
static int4 Sample(texture2d<float> image, sampler how, thread const float2* coordinates, constant PixelData& data,
                   uint i) {
    const float2 place = coordinates[data.coordinates[i]];
    const float4 color = image.sample(how, float2(place.x, 1 - place.y), bias(data.levelBiases[i]));
    return data.texturesOn >> i & 1 ? ToWhole(color) : int4(0);
}

// Without this a vector of no length would become one that is not a number.
static float3 Normalize(float3 vector) {
    const float size = length(vector);
    return size > 0 ? vector / size : float3(0);
}

static float3 Rotate(float4 rotation, float3 vector) {
    const float3 side = 2 * cross(rotation.xyz, vector);
    return vector + rotation.w * side + cross(rotation.xyz, side);
}

// An entry has a number from 0 to 1, and how far it is to the next one.
static float ReadLightTable(const device uint* table, float place, float first, float last) {
    const float whole = clamp(floor(place), first, last);
    const uint entry = table[int(whole) & 255];
    const float change = float(entry >> 12 & 2047) / 2047;
    return float(entry & 4095) / 4095 + (entry >> 23 & 1 ? -change : change) * (place - whole);
}

static float LookUp(LightTable use, const device uint* table, thread const float* inputs, bool isTwoSided) {
    const float input = inputs[use.input];
    if (use.isOneSided) {
        return use.scale * ReadLightTable(table, (isTwoSided ? abs(input) : max(input, 0.0f)) * 256, 0, 255);
    }
    return use.scale * ReadLightTable(table, input * 128, -128, 127);
}

static void AddLights(PixelInput input, constant PixelData& data, const device uint* tables,
                      thread const int4* textures, thread int4* colors) {
    constant Lighting& lighting = data.lighting;
    float3 normal = float3(0, 0, 1);
    if (lighting.hasBumpMap) {
        normal = float3(textures[lighting.bumpTexture].rgb) / 127.5f - 1;
        if (!lighting.readsBumpDepth) {
            normal.z = sqrt(max(1 - dot(normal.xy, normal.xy), 0.0f));
        }
    }
    const float size = length(input.rotation);
    normal = Rotate(size > 0 ? input.rotation / size : float4(0, 0, 0, 1), normal);
    const float3 view = Normalize(input.view);
    float4 diffuse = float4(lighting.ambient, 1);
    float4 highlights = float4(0, 0, 0, 1);
    for (uint i = 0; i < lighting.lightCount; i++) {
        const Light light = lighting.lights[i];
        const float3 way = light.isDirectional ? float3(light.place) : float3(light.place) + input.view;
        const float3 direction = Normalize(way);
        const float3 between = view + direction;
        const float3 middle = Normalize(between);
        const float facing = dot(direction, normal);
        const float inputs[8] = {dot(normal, middle), dot(view, middle), dot(normal, view), facing,
                                 dot(direction, float3(light.spotDirection)), 0, 0, 0};
        const auto lookUp = [&](uint use, uint table) {
            return LookUp(lighting.tables[use], tables + data.lightTables[table], inputs, light.isTwoSided);
        };

        float strength = 1;
        if (light.hasDistance) {
            const float place = saturate(light.distanceScale * length(way) + light.distanceBias) * 256;
            strength = ReadLightTable(tables + data.lightTables[16 + light.number], place, 0, 255);
        }
        if (light.hasSpot) {
            strength *= lookUp(2, 8 + light.number);
        }
        const float lit = light.isTwoSided ? abs(facing) : max(facing, 0.0f);
        diffuse.rgb += (float3(light.diffuse) * lit + float3(light.ambient)) * strength;

        float3 first = float3(light.highlights[0]) * (lighting.tables[0].isOn ? lookUp(0, 0) : 1);
        float3 second = float3(light.highlights[1]) * (lighting.tables[1].isOn ? lookUp(1, 1) : 1);
        const float red = lighting.tables[6].isOn ? lookUp(6, 6) : 1;
        second *= float3(red, lighting.tables[5].isOn ? lookUp(5, 5) : red, lighting.tables[4].isOn ? lookUp(4, 4) : red);
        const float squared = dot(between, between);
        const float narrowing = squared > 0 ? min(lit / squared, 1.0f) : 0;
        first *= light.narrowsHighlights[0] ? narrowing : 1;
        second *= light.narrowsHighlights[1] ? narrowing : 1;
        if (!lighting.hidesHighlights || lit > 0) {
            highlights.rgb += (first + second) * strength;
        }

        if (i + 1 == lighting.lightCount && lighting.tables[3].isOn) { // only the last light sets the alphas
            const float alpha = lookUp(3, 3);
            diffuse.a = lighting.setsAlphas[0] ? alpha : 1;
            highlights.a = lighting.setsAlphas[1] ? alpha : 1;
        }
    }
    colors[1] = ToWhole(diffuse);
    colors[2] = ToWhole(highlights);
}

// An entry has how far it is to the next one, with a sign, and then the share of the colour that is left.
static int3 AddFog(int3 color, float depth, constant PixelData& data, const device uint* tables) {
    const float place = (data.fog.isTurned ? 1 - depth : depth) * 128;
    const float whole = clamp(floor(place), 0.0f, 127.0f);
    const uint entry = tables[data.fogTable + uint(whole)];
    const float change = float(int(entry << 19) >> 19) / 2047;
    const float left = saturate(float(entry >> 13 & 2047) / 2047 + change * (place - whole));
    return int3(round(mix(float3(data.fog.color), float3(color), left)));
}

fragment float4 ColorPixel(PixelInput input [[stage_in]], constant PixelData& data [[buffer(0)]],
                           const device uint* tables [[buffer(1)]],
                           texture2d<float> texture0 [[texture(0)]], texture2d<float> texture1 [[texture(1)]],
                           texture2d<float> texture2 [[texture(2)]], sampler sampler0 [[sampler(0)]],
                           sampler sampler1 [[sampler(1)]], sampler sampler2 [[sampler(2)]]) {
    const float2 coordinates[3] = {input.coordinates0, input.coordinates1, input.coordinates2};
    const int4 textures[3] = {Sample(texture0, sampler0, coordinates, data, 0),
                              Sample(texture1, sampler1, coordinates, data, 1),
                              Sample(texture2, sampler2, coordinates, data, 2)};
    int4 vertexColors[3] = {ToWhole(input.color), int4(0), int4(0)};
    if (data.lighting.lightCount > 0) {
        AddLights(input, data, tables, textures, vertexColors);
    }
    int4 result = int4(0);
    // A stage sees the buffer as it was before the stage in front of it.
    int4 buffer = int4(0);
    int4 nextBuffer = Unpack(data.bufferColor);
    for (uint i = 0; i < 6; i++) {
        const Stage stage = data.stages[i];
        int3 colors[3];
        int3 alphas;
        for (uint j = 0; j < 3; j++) {
            uint source = stage.sources >> (4 * j) & 15;
            if (i == 0 && source == 15) { // nothing is in front of the first stage
                source = stage.sources >> 8 & 15;
            }
            colors[j] = GetColorOperand(stage.operands >> (4 * j) & 15,
                                        GetSource(source, stage.constant_, vertexColors, textures, buffer, result));
            alphas[j] = GetAlphaOperand(stage.operands >> (12 + 4 * j) & 7,
                                        GetSource(stage.sources >> (16 + 4 * j) & 15, stage.constant_, vertexColors,
                                                  textures, buffer, result));
        }
        const uint operation = stage.operations & 15;
        const int3 newColor = Combine(operation, colors[0], colors[1], colors[2]);
        const int newAlpha = operation == 7 ? newColor.r
                                            : Combine(stage.operations >> 16 & 15, int3(alphas[0]), int3(alphas[1]),
                                                      int3(alphas[2])).r;
        result = min(int4(newColor << (stage.scales & 3), newAlpha << (stage.scales >> 16 & 3)), 255);
        buffer = nextBuffer;
        if (i < 4 && data.bufferUpdates >> i & 1) {
            nextBuffer.rgb = result.rgb;
        }
        if (i < 4 && data.bufferUpdates >> (4 + i) & 1) {
            nextBuffer.a = result.a;
        }
    }
    if (!Compares(data.alphaCompare, result.a, int(data.alphaReference))) {
        discard_fragment();
    }
    if (data.fog.isOn) {
        result.rgb = AddFog(result.rgb, saturate(input.position.z), data, tables);
    }
    return float4(result) / 255;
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

const char* GetMetalPixelProgram() {
    static const std::string& text = *new std::string(std::string(kStart) + kPixelProgram);
    return text.c_str();
}

} // namespace Imamura::Graphics
