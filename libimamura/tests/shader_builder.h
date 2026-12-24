// Puts vertex programs together and saves them in the form of the 3DS's shader files.
#pragma once

#include <cstring>
#include <string>
#include <vector>

enum Operation {
    kAdd = 0x00,
    kDot3 = 0x01,
    kDot4 = 0x02,
    kDotHomogeneous = 0x03,
    kDistance = 0x04,
    kExponential = 0x05,
    kLogarithm = 0x06,
    kLight = 0x07,
    kMultiply = 0x08,
    kSetGreaterEqual = 0x09,
    kSetLess = 0x0A,
    kFloor = 0x0B,
    kMaximum = 0x0C,
    kMinimum = 0x0D,
    kReciprocal = 0x0E,
    kReciprocalRoot = 0x0F,
    kMoveAddress = 0x12,
    kMove = 0x13,
    kDotHomogeneousInverted = 0x18,
    kDistanceInverted = 0x19,
    kSetGreaterEqualInverted = 0x1A,
    kSetLessInverted = 0x1B,
    kBreak = 0x20,
    kNothing = 0x21,
    kEnd = 0x22,
    kBreakIf = 0x23,
    kCall = 0x24,
    kCallIf = 0x25,
    kCallIfSwitch = 0x26,
    kIfSwitch = 0x27,
    kIf = 0x28,
    kLoop = 0x29,
    kEmit = 0x2A,
    kJumpIf = 0x2C,
    kJumpIfSwitch = 0x2D,
    kCompare = 0x2E,
    kMultiplyAddInverted = 0x30,
    kMultiplyAdd = 0x38
};

// Both ways of writing a condition's two flags
enum FlagTest { kEither, kBoth, kFirst, kSecond };

struct Operand {
    int number;
    const char* parts = "xyzw";
    bool isNegative = false;
    int address = 0; // 1 for the address register's x, 2 for its y, 3 for the loop counter

    Operand operator-() const { return {number, parts, !isNegative, address}; }
};

inline Operand Input(int number, const char* parts = "xyzw") {
    return {number, parts};
}
inline Operand Temporary(int number, const char* parts = "xyzw") {
    return {0x10 + number, parts};
}
inline Operand Constant(int number, const char* parts = "xyzw", int address = 0) {
    return {0x20 + number, parts, false, address};
}

// Where a result goes: an output, or a temporary register
struct Target {
    int number;
    const char* parts = "xyzw";
};
inline Target Output(int number, const char* parts = "xyzw") {
    return {number, parts};
}
inline Target ToTemporary(int number, const char* parts = "xyzw") {
    return {0x10 + number, parts};
}

class ShaderBuilder {
public:
    int GetPosition() const { return static_cast<int>(m_code.size()); }

    void Add(Operation operation, Target target, Operand a, Operand b = {0}) {
        const unsigned word = operation << 26 | target.number << 21 | GetDescriptor(target.parts, a, b, {0});
        // The inverted forms take a constant as their second operand and not as their first.
        const bool isInverted = operation >= 0x18;
        m_code.push_back(word | (isInverted ? a.number << 14 | b.number << 7 | b.address << 19
                                            : a.number << 12 | b.number << 7 | a.address << 19));
    }
    void AddMultiplyAdd(Target target, Operand a, Operand b, Operand c) {
        const unsigned descriptor = GetDescriptor(target.parts, a, b, c);
        const bool isInverted = c.number >= 0x20;
        m_code.push_back((isInverted ? kMultiplyAddInverted : kMultiplyAdd) << 26 | target.number << 24 |
                         a.number << 17 | descriptor |
                         (isInverted ? b.number << 12 | c.number << 5 | c.address << 22
                                     : b.number << 10 | c.number << 5 | b.address << 22));
    }
    // The comparisons are equal, not equal, less, less or equal, greater, greater or equal.
    void AddCompare(int x, int y, Operand a, Operand b) {
        m_code.push_back(static_cast<unsigned>(kCompare) << 26 | x << 24 | y << 21 | a.number << 12 | b.number << 7 |
                         a.address << 19 | GetDescriptor("", a, b, {0}));
    }
    void AddFlow(Operation operation, int destination = 0, int count = 0) {
        m_code.push_back(static_cast<unsigned>(operation) << 26 | destination << 10 | count);
    }
    void AddFlowIf(Operation operation, FlagTest test, bool x, bool y, int destination, int count = 0) {
        m_code.push_back(static_cast<unsigned>(operation) << 26 | test << 22 | (x ? 1 << 25 : 0) | (y ? 1 << 24 : 0) |
                         destination << 10 | count);
    }
    // The number is of a switch, or of a loop's integers.
    void AddFlowNumber(Operation operation, int number, int destination, int count = 0) {
        m_code.push_back(static_cast<unsigned>(operation) << 26 | number << 22 | destination << 10 | count);
    }
    void SetDestination(int position, int destination, int count = 0) {
        m_code[position] = (m_code[position] & ~0x3FFFFFu) | destination << 10 | count;
    }

    // Kinds: 0 position, 1 rotation, 2 colour, 3 coordinates 0, 4 their third part, 5 and 6 the other coordinates
    void AddOutput(int kind, int output, int parts) { m_outputs.push_back({kind | output << 16, parts}); }
    void SetConstant(int number, unsigned x, unsigned y, unsigned z, unsigned w) {
        m_constants.push_back({2 | static_cast<unsigned>(number) << 16, x, y, z, w});
    }
    void SetInteger(int number, unsigned value) {
        m_constants.push_back({1 | static_cast<unsigned>(number) << 16, value, 0, 0, 0});
    }
    void SetSwitch(int number) { m_constants.push_back({static_cast<unsigned>(number) << 16, 1, 0, 0, 0}); }
    void SetStart(int start) { m_start = start; }
    void SetGeometry() { m_kind = 1; }

    std::vector<unsigned char> Build() const {
        std::vector<unsigned> words = {0x424C5644, 1, 0}; // the file, with one program
        const unsigned codeCount = static_cast<unsigned>(m_code.size());
        const unsigned descriptorCount = static_cast<unsigned>(m_descriptors.size());
        words.insert(words.end(), {0x504C5644, 0, 0x28, codeCount, 0x28 + codeCount * 4, descriptorCount, 0, 0, 0, 0});
        words.insert(words.end(), m_code.begin(), m_code.end());
        for (unsigned descriptor : m_descriptors) {
            words.insert(words.end(), {descriptor, 0});
        }
        words[2] = static_cast<unsigned>(words.size() * 4);
        const unsigned constants = static_cast<unsigned>(m_constants.size());
        const unsigned outputs = static_cast<unsigned>(m_outputs.size());
        words.insert(words.end(), {0x454C5644, m_kind << 16, m_start, codeCount, 0, 0, 0x40, constants, 0, 0,
                                   0x40 + constants * 20, outputs, 0, 0, 0, 0});
        for (const auto& constant : m_constants) {
            words.insert(words.end(), constant.begin(), constant.end());
        }
        for (const auto& output : m_outputs) {
            words.insert(words.end(), output.begin(), output.end());
        }
        std::vector<unsigned char> file(words.size() * 4);
        std::memcpy(file.data(), words.data(), file.size());
        return file;
    }

private:
    static unsigned GetParts(const Operand& operand) {
        unsigned bits = 0;
        for (int i = 0; i < 4; i++) {
            // A shorter list repeats its last part.
            const std::size_t last = std::strlen(operand.parts) - 1;
            const char part = operand.parts[static_cast<std::size_t>(i) < last ? static_cast<std::size_t>(i) : last];
            bits = bits << 2 | static_cast<unsigned>(std::strchr("xyzw", part) - "xyzw");
        }
        return bits << 1 | (operand.isNegative ? 1 : 0);
    }

    // The parts and signs of the operands are in a table, which instructions with the same ones share.
    unsigned GetDescriptor(const char* parts, const Operand& a, const Operand& b, const Operand& c) {
        unsigned descriptor = GetParts(a) << 4 | GetParts(b) << 13 | GetParts(c) << 22;
        for (const char* part = parts; *part; part++) {
            descriptor |= 8u >> (std::strchr("xyzw", *part) - "xyzw");
        }
        for (unsigned i = 0; i < m_descriptors.size(); i++) {
            if (m_descriptors[i] == descriptor) {
                return i;
            }
        }
        m_descriptors.push_back(descriptor);
        return static_cast<unsigned>(m_descriptors.size() - 1);
    }

    std::vector<unsigned> m_code;
    std::vector<unsigned> m_descriptors;
    std::vector<std::vector<unsigned>> m_constants;
    std::vector<std::vector<int>> m_outputs;
    unsigned m_start = 0;
    unsigned m_kind = 0;
};
