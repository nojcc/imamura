// GetMeaning and ReadOutputs are written after libctru (source/gpu/shbin.c), and changed. Its license is in
// libimamura/licenses/libctru.txt.
#include "graphics/shader_file.h"

#include <algorithm>
#include <bit>
#include <cstring>

namespace Imamura::Graphics {
namespace {

constexpr unsigned kFileMark = 0x424C5644;    // DVLB
constexpr unsigned kCodeMark = 0x504C5644;    // DVLP
constexpr unsigned kProgramMark = 0x454C5644; // DVLE
constexpr unsigned kMaximumCode = 4096;
constexpr unsigned kMaximumDescriptors = 128;
constexpr unsigned kNoMeaning = 0x1F;

// Reads numbers and remembers when one was not in the file.
class Reader {
public:
    Reader(const void* data, std::uint64_t size) : m_data(static_cast<const unsigned char*>(data)), m_size(size) {}

    unsigned Read(std::uint64_t offset, unsigned size) {
        unsigned value = 0;
        if (offset > m_size || size > m_size - offset) {
            m_isDamaged = true;
            return 0;
        }
        for (unsigned i = 0; i < size; i++) {
            value |= static_cast<unsigned>(m_data[offset + i]) << (8 * i);
        }
        return value;
    }
    unsigned Read32(std::uint64_t offset) { return Read(offset, 4); }

    // Whether a table of so many entries fits into the file.
    bool HasTable(std::uint64_t offset, unsigned count, unsigned entrySize) {
        m_isDamaged = m_isDamaged || offset > m_size || std::uint64_t{count} * entrySize > m_size - offset;
        return !m_isDamaged;
    }
    bool IsDamaged() const { return m_isDamaged; }

private:
    const unsigned char* m_data;
    std::uint64_t m_size;
    bool m_isDamaged = false;
};

// The number the chip has for the first part of an output's meaning, and how many parts it has.
struct Meaning {
    unsigned first;
    int count;
};
Meaning GetMeaning(unsigned kind) {
    switch (kind) {
        case 0: return {0, 4};   // position
        case 1: return {4, 4};   // rotation for the lighting
        case 2: return {8, 4};   // colour
        case 3: return {12, 2};  // coordinates of texture 0
        case 4: return {16, 1};  // their third part
        case 5: return {14, 2};  // coordinates of texture 1
        case 6: return {22, 2};  // coordinates of texture 2
        case 8: return {18, 3};  // direction to the viewer
        default: return {kNoMeaning, 0};
    }
}

bool ReadConstants(Reader& reader, std::uint64_t table, unsigned count, ShaderProgram* program) {
    for (unsigned i = 0; i < count; i++) {
        const std::uint64_t entry = table + 20 * i;
        const unsigned kind = reader.Read(entry, 2);
        const unsigned index = reader.Read(entry + 2, 2);
        const unsigned value = reader.Read32(entry + 4);
        if (kind == 0 && index < 16) {
            program->switches |= (value & 1) << index;
        } else if (kind == 1 && index < 4) {
            program->integers[index] = value;
        } else if (kind == 2 && index < 96) {
            ShaderConstant constant{static_cast<int>(index), {}};
            for (int j = 0; j < 4; j++) {
                constant.values[j] = reader.Read32(entry + 4 + 4 * j) & 0xFFFFFF;
            }
            program->constants.push_back(constant);
        } else {
            return false;
        }
    }
    return true;
}

bool ReadOutputs(Reader& reader, std::uint64_t table, unsigned count, ShaderProgram* program) {
    std::array<unsigned, 16> maps;
    maps.fill(0x1F1F1F1F);
    for (unsigned i = 0; i < count; i++) {
        const std::uint64_t entry = table + 8 * i;
        const unsigned output = reader.Read(entry + 2, 2);
        const unsigned parts = reader.Read(entry + 4, 2);
        if (output >= maps.size()) {
            return false;
        }
        program->outputMask |= 1u << output;
        Meaning meaning = GetMeaning(reader.Read(entry, 2));
        for (int part = 0; part < 4 && meaning.count > 0; part++) {
            if (parts >> part & 1) {
                maps[output] = (maps[output] & ~(0xFFu << (8 * part))) | meaning.first++ << (8 * part);
                meaning.count--;
            }
        }
    }
    for (unsigned output = 0; output < maps.size(); output++) {
        if (program->outputMask >> output & 1) {
            program->outputMap.push_back(maps[output]);
        }
    }
    return program->outputMap.size() <= 7;
}

} // namespace

bool ReadShaderFile(const void* data, std::uint64_t size, ShaderFile* file, std::string* error) {
    const auto fail = [&](const char* reason) {
        *error = reason;
        return false;
    };
    *file = {};
    Reader reader(data, size);
    if (reader.Read32(0) != kFileMark) {
        return fail("it is not a file of shader programs");
    }
    const unsigned programs = reader.Read32(4);
    if (!reader.HasTable(8, programs, 4)) {
        return fail("the list of programs does not fit into the file");
    }
    const std::uint64_t code = 8 + std::uint64_t{4} * programs;
    const unsigned codeCount = reader.Read32(code + 12);
    const unsigned descriptorCount = reader.Read32(code + 20);
    const std::uint64_t codeTable = code + reader.Read32(code + 8);
    const std::uint64_t descriptorTable = code + reader.Read32(code + 16);
    if (reader.Read32(code) != kCodeMark || codeCount > kMaximumCode || descriptorCount > kMaximumDescriptors ||
        !reader.HasTable(codeTable, codeCount, 4) || !reader.HasTable(descriptorTable, descriptorCount, 8)) {
        return fail("the code is damaged");
    }
    for (unsigned i = 0; i < codeCount; i++) {
        file->code.push_back(reader.Read32(codeTable + 4 * i));
    }
    for (unsigned i = 0; i < descriptorCount; i++) {
        file->descriptors.push_back(reader.Read32(descriptorTable + 8 * i));
    }
    for (unsigned i = 0; i < programs; i++) {
        const std::uint64_t start = reader.Read32(8 + 4 * i);
        ShaderProgram program;
        program.isGeometry = reader.Read(start + 6, 1) != 0;
        program.start = reader.Read32(start + 8);
        const std::uint64_t constants = start + reader.Read32(start + 0x18);
        const unsigned constantCount = reader.Read32(start + 0x1C);
        const std::uint64_t outputs = start + reader.Read32(start + 0x28);
        const unsigned outputCount = reader.Read32(start + 0x2C);
        if (reader.Read32(start) != kProgramMark || program.start >= codeCount ||
            !reader.HasTable(constants, constantCount, 20) || !reader.HasTable(outputs, outputCount, 8) ||
            !ReadConstants(reader, constants, constantCount, &program) ||
            !ReadOutputs(reader, outputs, outputCount, &program)) {
            return fail("a program is damaged");
        }
        file->programs.push_back(program);
    }
    return !reader.IsDamaged() || fail("it ends too early");
}

} // namespace Imamura::Graphics
