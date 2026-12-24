// Reads the files that hold the 3DS's shader programs. libctru calls the form DVLB.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace Imamura::Graphics {

struct ShaderConstant {
    int index;
    std::array<unsigned, 4> values; // of 24 bits
};

struct ShaderProgram {
    bool isGeometry = false;
    unsigned start = 0;
    unsigned outputMask = 0;
    std::vector<unsigned> outputMap; // for each output in the mask, in the form of the registers after kOutputCount
    unsigned switches = 0;
    std::array<unsigned, 4> integers{};
    std::vector<ShaderConstant> constants;
};

struct ShaderFile {
    std::vector<unsigned> code;
    std::vector<unsigned> descriptors;
    std::vector<ShaderProgram> programs;
};

// False, with the reason, when the file is damaged.
bool ReadShaderFile(const void* data, std::uint64_t size, ShaderFile* file, std::string* error);

} // namespace Imamura::Graphics
