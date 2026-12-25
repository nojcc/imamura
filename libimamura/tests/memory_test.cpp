#include "imamura/memory.h"

#include <cstdint>
#include <cstring>
#include <tuple>

#include "test.h"

using namespace Imamura;

static unsigned char* At(unsigned programAddress) {
    return static_cast<unsigned char*>(GetProgramMemory(programAddress, 1));
}

static void Areas() {
    for (const auto& [program, chip, size] : {std::tuple{0x14000000u, 0x20000000u, 0x8000000u},
                                              std::tuple{0x1F000000u, 0x18000000u, 0x600000u}}) {
        for (const unsigned offset : {0u, 1u, size / 2 + 3, size - 1}) {
            unsigned char* memory = At(program + offset);
            CHECK(memory && *memory == 0);
            CHECK(memory == GetGraphicsMemory(chip + offset, 1));
            CHECK(GetProgramAddress(memory) == program + offset);
            CHECK(GetChipAddress(program + offset) == chip + offset);
        }
        // Nothing in front of it, and nothing behind it but the end itself
        CHECK(!GetProgramMemory(program - 1, 1) && !GetProgramMemory(program - 1, 0));
        CHECK(GetProgramMemory(program, size) && !GetProgramMemory(program, size + 1));
        CHECK(!GetProgramMemory(program + size - 3, 4) && !GetProgramMemory(program + 4, 0xFFFFFFFF));
        void* end = GetProgramMemory(program + size, 0);
        CHECK(end && end == GetGraphicsMemory(chip + size, 0));
        CHECK(GetProgramAddress(end) == program + size && GetChipAddress(program + size) == chip + size);
        CHECK(!GetProgramMemory(program + size, 1) && !GetProgramMemory(program + size + 1, 0));
        CHECK(GetChipAddress(program - 1) == 0 && GetChipAddress(program + size + 1) == 0);
    }
    // An address of one kind is not one of the other, or names another place.
    CHECK(!GetProgramMemory(kMainMemory, 1));
    CHECK(GetProgramMemory(kVideoMemory, 1) && GetProgramMemory(kVideoMemory, 1) != GetGraphicsMemory(kVideoMemory, 1));
    CHECK(!GetGraphicsMemory(kProgramMainMemory, 1) && !GetGraphicsMemory(kProgramVideoMemory, 1));
}

static void Pointers() {
    CHECK(GetProgramAddress(nullptr) == 0 && !GetProgramMemory(0, 0) && GetChipAddress(0) == 0);
    int other = 0;
    CHECK(GetProgramAddress(&other) == 0);
    unsigned char* start = At(kProgramMainMemory);
    CHECK(GetProgramAddress(start - 1) == 0);
    // The lower half of its address is as if it were inside.
    if constexpr (sizeof(std::uintptr_t) > 4) {
        const std::uintptr_t far = reinterpret_cast<std::uintptr_t>(start) + (std::uintptr_t{1} << 31 << 1);
        CHECK(GetProgramAddress(reinterpret_cast<void*>(far)) == 0);
    }
    // Between the areas
    CHECK(GetProgramAddress(start + kMainMemorySize) == 0x1C000000);
    CHECK(GetProgramAddress(start + kMainMemorySize + 1) == 0);
    CHECK(At(kProgramVideoMemory) - start == kProgramVideoMemory - kProgramMainMemory);
    CHECK(GetProgramAddress(At(kProgramVideoMemory) + kVideoMemorySize + 1) == 0);
}

// A sample for the sound chip and a picture for the graphics chip next to each other
static void Shared() {
    const unsigned address = kProgramMainMemory + 0x123450;
    std::memcpy(GetProgramMemory(address, 8), "samples!picture!", 16);
    CHECK(std::memcmp(GetGraphicsMemory(GetChipAddress(address), 8), "samples!", 8) == 0);
    CHECK(std::memcmp(GetGraphicsMemory(GetChipAddress(address) + 8, 8), "picture!", 8) == 0);
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"areas", Areas}, {"pointers", Pointers}, {"shared", Shared}};
    return RunCase(cases, argc, argv);
}
