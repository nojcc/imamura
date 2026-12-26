#include "imamura/memory.h"

#include <cstdint>
#include <cstdlib>

namespace Imamura {
namespace {

constexpr unsigned kStart = kVideoMemory;
constexpr unsigned kBlockSize = kMainMemory + kMainMemorySize - kStart;

// Both areas, as far apart as their addresses. Made when first used and never freed. The system gives it real memory
// only where something is written.
unsigned char* GetBlock() {
    static unsigned char* const block = static_cast<unsigned char*>(std::calloc(kBlockSize, 1));
    return block;
}

// How much of the area an address is in follows it: 0 at the area's end, and -1 outside both.
long long GetRest(unsigned address) {
    if (address >= kVideoMemory && address <= kVideoMemory + kVideoMemorySize) {
        return kVideoMemory + kVideoMemorySize - address;
    }
    if (address >= kMainMemory && address <= kMainMemory + kMainMemorySize) {
        return kMainMemory + kMainMemorySize - address;
    }
    return -1;
}

} // namespace

void* GetGraphicsMemory(unsigned address, unsigned size) {
    return GetRest(address) >= size && GetBlock() ? GetBlock() + (address - kStart) : nullptr;
}

unsigned GetGraphicsAddress(const void* pointer) {
    // As numbers, because the pointer may be to memory that has nothing to do with the block.
    const std::uintptr_t offset =
        reinterpret_cast<std::uintptr_t>(pointer) - reinterpret_cast<std::uintptr_t>(GetBlock());
    if (!pointer || !GetBlock() || offset > kBlockSize) {
        return 0;
    }
    const unsigned address = kStart + static_cast<unsigned>(offset);
    return GetRest(address) >= 0 ? address : 0;
}

} // namespace Imamura
