#include "imamura/commands.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <vector>

#include "graphics/shader_file.h"

namespace Imamura {
namespace {

constexpr unsigned kEndValue = 0x12345678;
constexpr int kMaximumValues = 256; // in one command

// Packs four numbers of 24 bits into three words, the last number first.
void PackNumbers(const unsigned (&numbers)[4], unsigned* words) {
    words[0] = numbers[3] << 8 | numbers[2] >> 16;
    words[1] = numbers[2] << 16 | numbers[1] >> 8;
    words[2] = numbers[1] << 24 | numbers[0];
}

// The numbers are like those of the processor, with fewer bits.
unsigned PackFloat(float value, int exponentBits, int fractionBits) {
    const unsigned bits = std::bit_cast<unsigned>(value);
    const unsigned sign = bits >> 31 << (exponentBits + fractionBits);
    const int highest = (1 << exponentBits) - 1;
    const int exponent = static_cast<int>(bits >> 23 & 0xFF) - 127 + highest / 2;
    if (exponent <= 0) {
        return sign; // too small to be told from 0
    }
    if (exponent >= highest) {
        return sign | static_cast<unsigned>(highest) << fractionBits; // infinity
    }
    return sign | static_cast<unsigned>(exponent) << fractionBits | (bits & 0x7FFFFF) >> (23 - fractionBits);
}

unsigned GetWhole(float value, float one, unsigned highest) {
    return value > 0 ? static_cast<unsigned>(std::min(value * one, static_cast<float>(highest))) : 0;
}

} // namespace

unsigned GetFloat16(float value) {
    return PackFloat(value, 5, 10);
}

unsigned GetFloat20(float value) {
    return PackFloat(value, 7, 12);
}

unsigned GetFloat24(float value) {
    return PackFloat(value, 7, 16);
}

CommandWriter::CommandWriter(unsigned address, unsigned size)
    : m_words(address % 16 == 0 ? static_cast<unsigned*>(GetGraphicsMemory(address, size)) : nullptr),
      m_capacity(m_words ? size / 4 : 0) {}

void CommandWriter::Write(unsigned id, unsigned value, unsigned mask) {
    WriteValues(id, &value, 1, mask, false);
}

void CommandWriter::WriteFollowing(unsigned id, const unsigned* values, int count) {
    WriteValues(id, values, count, 0xF, true);
}

void CommandWriter::WriteRepeated(unsigned id, const unsigned* values, int count) {
    WriteValues(id, values, count, 0xF, false);
}

void CommandWriter::WriteConstants(int first, const float* values, int count) {
    WriteValues(kConstantIndex, std::vector{static_cast<unsigned>(first)}.data(), 1, 0xF, false);
    std::vector<unsigned> words(static_cast<std::size_t>(count) * 3);
    for (int i = 0; i < count; i++) {
        const unsigned numbers[4] = {GetFloat24(values[4 * i]), GetFloat24(values[4 * i + 1]),
                                     GetFloat24(values[4 * i + 2]), GetFloat24(values[4 * i + 3])};
        PackNumbers(numbers, &words[3 * i]);
    }
    WriteRepeated(kConstantIndex + 1, words.data(), static_cast<int>(words.size()));
}

void CommandWriter::WriteFixedAttribute(int attribute, const float (&values)[4]) {
    unsigned words[4] = {static_cast<unsigned>(attribute)};
    const unsigned numbers[4] = {GetFloat24(values[0]), GetFloat24(values[1]), GetFloat24(values[2]),
                                 GetFloat24(values[3])};
    PackNumbers(numbers, &words[1]);
    WriteFollowing(kFixedAttribute, words, 4);
}

// An entry has the number in 12 bits, then 11 bits and a sign for how far it is to the next one.
void CommandWriter::WriteLightTable(int table, const float (&values)[kLightTableSize + 1]) {
    unsigned entries[kLightTableSize];
    for (int i = 0; i < kLightTableSize; i++) {
        const float change = values[i + 1] - values[i];
        entries[i] = GetWhole(values[i], 4096, 0xFFF) | GetWhole(std::abs(change), 2048, 0x7FF) << 12 |
                     (change < 0 ? 1u << 23 : 0);
    }
    Write(kLightTableIndex, static_cast<unsigned>(table) << 8);
    WriteRepeated(kLightTable, entries, kLightTableSize);
}

// Here the change comes first, in 13 bits with its sign, and the number has 11.
void CommandWriter::WriteFogTable(const float (&values)[kFogTableSize + 1]) {
    unsigned entries[kFogTableSize];
    for (int i = 0; i < kFogTableSize; i++) {
        const int change = static_cast<int>(std::clamp(values[i + 1] - values[i], -2.f, 1.999f) * 2048);
        entries[i] = (static_cast<unsigned>(change) & 0x1FFF) | GetWhole(values[i], 2048, 0x7FF) << 13;
    }
    Write(kFogTableIndex, 0);
    WriteRepeated(kFogTable, entries, kFogTableSize);
}

bool CommandWriter::LoadVertexProgram(const void* data, unsigned long long size, int index) {
    Graphics::ShaderFile file;
    std::string error;
    bool isRead = Graphics::ReadShaderFile(data, size, &file, &error);
    if (isRead && (index < 0 || index >= static_cast<int>(file.programs.size()) || file.programs[index].isGeometry)) {
        error = "there is no such vertex program";
        isRead = false;
    }
    if (!isRead) {
        std::fprintf(stderr, "A vertex program could not be loaded: %s\n", error.c_str());
        return false;
    }
    const Graphics::ShaderProgram& program = file.programs[index];
    Write(kCodeIndex, 0);
    WriteRepeated(kCode, file.code.data(), static_cast<int>(file.code.size()));
    Write(kDescriptorIndex, 0);
    WriteRepeated(kDescriptors, file.descriptors.data(), static_cast<int>(file.descriptors.size()));
    Write(kProgramStart, 0x7FFF0000 | program.start);
    Write(kOutputMask, program.outputMask);
    Write(kOutputCount, static_cast<unsigned>(program.outputMap.size()));
    WriteFollowing(kOutputCount + 1, program.outputMap.data(), static_cast<int>(program.outputMap.size()));
    Write(kSwitches, 0x7FFF0000 | program.switches);
    WriteFollowing(kIntegers, program.integers.data(), 4);
    for (const Graphics::ShaderConstant& constant : program.constants) {
        unsigned words[4] = {static_cast<unsigned>(constant.index)};
        const unsigned numbers[4] = {constant.values[0], constant.values[1], constant.values[2], constant.values[3]};
        PackNumbers(numbers, &words[1]);
        WriteFollowing(kConstantIndex, words, 4);
    }
    return true;
}

unsigned CommandWriter::Finish() {
    Write(kListEnd, kEndValue);
    while (m_count % 4 != 0 && !m_isFull) { // the chip's lists are in units of 16 bytes
        Write(kListEnd, kEndValue);
    }
    return m_isFull ? 0 : m_count * 4;
}

void CommandWriter::WriteValues(unsigned id, const unsigned* values, int count, unsigned mask, bool isFollowing) {
    while (count > 0) {
        const int part = std::min(count, kMaximumValues);
        const unsigned words = static_cast<unsigned>(part + 1 + (part + 1) % 2);
        if (m_isFull || words > m_capacity - m_count) {
            m_isFull = true;
            return;
        }
        unsigned* command = m_words + m_count;
        command[0] = values[0];
        command[1] = id | mask << 16 | static_cast<unsigned>(part - 1) << 20 | (isFollowing ? 1u << 31 : 0);
        std::copy(values + 1, values + part, command + 2);
        if ((part + 1) % 2 != 0) {
            command[part + 1] = 0;
        }
        m_count += words;
        values += part;
        count -= part;
        id += isFollowing ? static_cast<unsigned>(part) : 0;
    }
}

} // namespace Imamura
