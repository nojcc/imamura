// Follows a command list as the graphics chip does. Nothing here draws.
#pragma once

#include <array>
#include <functional>
#include <string>

#include "imamura/commands.h"

namespace Imamura::Graphics {

constexpr unsigned kRegisterCount = 0x300;
constexpr unsigned kConstantCount = 96;
constexpr unsigned kCodeSize = 4096;
constexpr unsigned kDescriptorCount = 128;
constexpr unsigned kFixedAttributeCount = 12;

typedef std::array<float, 4> Vector;
typedef std::array<unsigned, kLightTableSize> LightTable;

// What a list leaves behind for the ones after it.
struct State {
    std::array<unsigned, kRegisterCount> registers{};
    std::array<Vector, kConstantCount> constants{};
    std::array<Vector, kFixedAttributeCount> fixedAttributes{};
    std::array<unsigned, kCodeSize> code{};
    std::array<unsigned, kDescriptorCount> descriptors{};
    std::array<LightTable, kLightTableCount> lightTables{};
    std::array<unsigned, kFogTableSize> fogTable{};
    unsigned codeVersion = 0; // goes up when the code or the descriptors change

    // The words of a constant or a fixed attribute that is not complete yet
    std::array<unsigned, 4> words{};
    int wordCount = 0;
};

// Turn the chip's numbers of 16, 20 and 24 bits into the processor's.
float ReadFloat16(unsigned bits);
float ReadFloat20(unsigned bits);
float ReadFloat24(unsigned bits);

// Called for each draw, with the state it has.
typedef std::function<void(const State& state, bool isIndexed)> DrawFunction;

// Runs a list and the ones it jumps to. False, with the reason, when a part of it is not one the chip could run. What
// came before that has been done.
bool RunList(State* state, unsigned address, unsigned size, const DrawFunction& draw, std::string* error);

} // namespace Imamura::Graphics
