#include "imamura/memory.h"

#include <cstdint>
#include <cstdlib>

namespace Imamura {
namespace {

struct Area {
    unsigned program;
    unsigned chip;
    unsigned size;
};

constexpr Area kAreas[] = {
    {kProgramMainMemory, kMainMemory, kMainMemorySize},
    {kProgramVideoMemory, kVideoMemory, kVideoMemorySize},
};
constexpr unsigned kBlockSize = kProgramVideoMemory + kVideoMemorySize - kProgramMainMemory;

// The areas are as far apart as on the 3DS. The end of the first is then not the start of the second. Made when first
// used and never freed. The system gives it real memory only where something is written.
unsigned char* GetBlock() {
    static unsigned char* const block = static_cast<unsigned char*>(std::calloc(kBlockSize, 1));
    return block;
}

// The area an address is in, or at the end of
const Area* FindArea(unsigned address, unsigned Area::*start) {
    for (const Area& area : kAreas) {
        if (address >= area.*start && address - area.*start <= area.size) {
            return &area;
        }
    }
    return nullptr;
}

void* Find(unsigned address, unsigned size, unsigned Area::*start) {
    const Area* area = FindArea(address, start);
    if (!area || size > area->size - (address - area->*start) || !GetBlock()) {
        return nullptr;
    }
    return GetBlock() + (area->program - kProgramMainMemory) + (address - area->*start);
}

} // namespace

void* GetGraphicsMemory(unsigned address, unsigned size) {
    return Find(address, size, &Area::chip);
}

void* GetProgramMemory(unsigned address, unsigned size) {
    return Find(address, size, &Area::program);
}

unsigned GetProgramAddress(const void* pointer) {
    // As numbers, because the pointer may be to memory that has nothing to do with the block.
    const std::uintptr_t offset = reinterpret_cast<std::uintptr_t>(pointer) - reinterpret_cast<std::uintptr_t>(GetBlock());
    if (!pointer || !GetBlock() || offset > kBlockSize) {
        return 0;
    }
    const unsigned address = kProgramMainMemory + static_cast<unsigned>(offset);
    return FindArea(address, &Area::program) ? address : 0;
}

unsigned GetChipAddress(unsigned programAddress) {
    const Area* area = FindArea(programAddress, &Area::program);
    return area ? area->chip + (programAddress - area->program) : 0;
}

} // namespace Imamura
