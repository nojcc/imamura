#include "graphics/list.h"

#include <bit>
#include <cmath>
#include <cstdio>

#include "imamura/commands.h"

namespace Imamura::Graphics {
namespace {

// A list that goes on for longer is taken for one that never ends. The game's take about 8,000 words a frame.
constexpr unsigned kMaximumWords = 0x1000000;
constexpr unsigned kIsFloat32 = 0x80000000;

float UnpackFloat(unsigned bits, int exponentBits, int fractionBits) {
    const unsigned highest = (1u << exponentBits) - 1;
    const unsigned sign = bits >> (exponentBits + fractionBits) & 1;
    const unsigned exponent = bits >> fractionBits & highest;
    const unsigned fraction = bits & ((1u << fractionBits) - 1);
    if (exponent == 0 && fraction == 0) {
        return sign ? -0.0f : 0.0f;
    }
    const unsigned exponent32 = exponent == highest ? 0xFF : exponent + 127 - highest / 2;
    return std::bit_cast<float>(sign << 31 | exponent32 << 23 | fraction << (23 - fractionBits));
}

class ListRunner {
public:
    ListRunner(State* state, const DrawFunction& draw, std::string* error)
        : m_state(*state), m_registers(state->registers), m_draw(draw), m_error(*error) {}

    bool Run(unsigned address, unsigned size) {
        if (!Jump(address, size)) {
            return false;
        }
        while (m_position + 1 < m_count && !m_hasEnded) {
            if (!RunCommand()) {
                return false;
            }
        }
        return true;
    }

private:
    bool Fail(const char* reason) {
        m_error = reason;
        return false;
    }
    template <typename... Arguments> bool Fail(const char* format, Arguments... arguments) {
        char text[160];
        std::snprintf(text, sizeof(text), format, arguments...);
        m_error = text;
        return false;
    }

    bool Jump(unsigned address, unsigned size) {
        m_words = address % 8 == 0 ? static_cast<const unsigned*>(GetGraphicsMemory(address, size)) : nullptr;
        m_count = size / 4;
        m_position = 0;
        m_hasJumped = true;
        return m_words || Fail("a list at 0x%08X, of 0x%X bytes, is not in the graphics memory", address, size);
    }

    bool RunCommand() {
        const unsigned header = m_words[m_position + 1];
        const unsigned id = header & 0xFFFF;
        const unsigned mask = header >> 16 & 0xF;
        const unsigned count = (header >> 20 & 0xFF) + 1;
        const unsigned next = header >> 31;
        if (count - 1 > m_count - m_position - 2) {
            return Fail("a command for register 0x%03X goes on after the end of its list", id);
        }
        m_total += count + 1;
        if (m_total > kMaximumWords) {
            return Fail("the list does not end");
        }
        const unsigned* values = m_words + m_position;
        m_position += (count + 2) / 2 * 2; // commands start at multiples of 8 bytes
        m_hasJumped = false;
        // What follows a jump, or the end, in the same command is not run.
        for (unsigned i = 0; i < count && !m_hasJumped && !m_hasEnded; i++) {
            const unsigned value = values[i == 0 ? 0 : i + 1];
            if (!WriteRegister(id + i * next, value, mask)) {
                return false;
            }
        }
        return true;
    }

    bool WriteRegister(unsigned id, unsigned value, unsigned mask) {
        if (id >= kRegisterCount) {
            return Fail("there is no register 0x%X", id);
        }
        unsigned bits = 0;
        for (int i = 0; i < 4; i++) {
            bits |= mask >> i & 1 ? 0xFFu << (8 * i) : 0;
        }
        value = m_registers[id] = (m_registers[id] & ~bits) | (value & bits);
        switch (id) {
            case kListEnd:
                m_hasEnded = true;
                return true;
            case kJump0:
            case kJump1:
                return Jump((m_registers[id - kJump0 + kListAddress0] & 0x1FFFFFFF) * 8,
                            (m_registers[id - kJump0 + kListSize0] & 0x1FFFFF) * 8);
            case kDrawVertices:
            case kDrawIndexed:
                m_draw(m_state, id == kDrawIndexed);
                return true;
            case kFixedAttribute:
            case kConstantIndex:
                m_state.wordCount = 0;
                return true;
            case kFixedAttribute + 1:
            case kFixedAttribute + 2:
            case kFixedAttribute + 3:
                return AddFixedAttributeWord(value);
        }
        if (id > kConstantIndex && id <= kConstantIndex + 8) {
            return AddConstantWord(value);
        }
        if (id >= kCode && id < kCode + 8) {
            return AddProgramWord(m_state.code, m_registers[kCodeIndex], value, "code");
        }
        if (id >= kDescriptors && id < kDescriptors + 8) {
            return AddProgramWord(m_state.descriptors, m_registers[kDescriptorIndex], value, "operand descriptors");
        }
        if (id >= kLightTable && id < kLightTable + 8) {
            return AddLightTableEntry(value);
        }
        if (id >= kFogTable && id < kFogTable + 8) {
            unsigned& index = m_registers[kFogTableIndex];
            m_state.fogTable[index++ % kFogTableSize] = value;
        }
        return true;
    }

    // Four numbers of 24 bits are in three words, the last number first.
    Vector ReadNumbers() const {
        const auto& words = m_state.words;
        return {ReadFloat24(words[2] & 0xFFFFFF), ReadFloat24((words[1] & 0xFFFF) << 8 | words[2] >> 24),
                ReadFloat24((words[0] & 0xFF) << 16 | words[1] >> 16), ReadFloat24(words[0] >> 8)};
    }

    bool AddFixedAttributeWord(unsigned value) {
        m_state.words[m_state.wordCount++] = value;
        if (m_state.wordCount == 3) {
            m_state.wordCount = 0;
            unsigned& index = m_registers[kFixedAttribute];
            if (index == 15) {
                return Fail("the list gives its vertices itself, which is not supported");
            }
            if (index >= kFixedAttributeCount) {
                return Fail("there is no vertex attribute %u", index);
            }
            m_state.fixedAttributes[index++] = ReadNumbers();
        }
        return true;
    }

    bool AddConstantWord(unsigned value) {
        unsigned& index = m_registers[kConstantIndex];
        const bool isFloat32 = index & kIsFloat32;
        m_state.words[m_state.wordCount++] = value;
        if (m_state.wordCount == (isFloat32 ? 4 : 3)) {
            m_state.wordCount = 0;
            const unsigned constant = index & 0xFF;
            if (constant >= kConstantCount) {
                return Fail("there is no constant %u", constant);
            }
            if (isFloat32) {
                for (int i = 0; i < 4; i++) {
                    m_state.constants[constant][i] = std::bit_cast<float>(m_state.words[3 - i]);
                }
            } else {
                m_state.constants[constant] = ReadNumbers();
            }
            index++;
        }
        return true;
    }

    // After the last entry of a table comes its first one again.
    bool AddLightTableEntry(unsigned value) {
        unsigned& index = m_registers[kLightTableIndex];
        const unsigned table = index >> 8 & 0x1F;
        if (table >= kLightTableCount) {
            return Fail("there is no light table %u", table);
        }
        m_state.lightTables[table][index & 0xFF] = value;
        index = (index & ~0xFFu) | ((index + 1) & 0xFF);
        return true;
    }

    template <std::size_t N>
    bool AddProgramWord(std::array<unsigned, N>& words, unsigned& index, unsigned value, const char* what) {
        if (index >= N) {
            return Fail("the vertex program has too much %s", what);
        }
        if (words[index] != value) {
            words[index] = value;
            m_state.codeVersion++;
        }
        index++;
        return true;
    }

    State& m_state;
    std::array<unsigned, kRegisterCount>& m_registers;
    const DrawFunction& m_draw;
    std::string& m_error;
    const unsigned* m_words = nullptr;
    unsigned m_count = 0;
    unsigned m_position = 0;
    unsigned m_total = 0;
    bool m_hasJumped = false;
    bool m_hasEnded = false;
};

} // namespace

float ReadFloat16(unsigned bits) {
    return UnpackFloat(bits, 5, 10);
}

float ReadFloat20(unsigned bits) {
    return UnpackFloat(bits, 7, 12);
}

float ReadFloat24(unsigned bits) {
    return UnpackFloat(bits, 7, 16);
}

bool RunList(State* state, unsigned address, unsigned size, const DrawFunction& draw, std::string* error) {
    return ListRunner(state, draw, error).Run(address, size);
}

} // namespace Imamura::Graphics
