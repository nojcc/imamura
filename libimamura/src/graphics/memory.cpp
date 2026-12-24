#include <cstdlib>

#include "imamura/commands.h"

namespace Imamura {

void* GetGraphicsMemory(unsigned address, unsigned size) {
    // Made when first used and never freed. The system gives it real memory only where something is written.
    static unsigned char* const video = static_cast<unsigned char*>(std::calloc(kVideoMemorySize, 1));
    static unsigned char* const main = static_cast<unsigned char*>(std::calloc(kMainMemorySize, 1));
    const auto find = [&](unsigned char* area, unsigned start, unsigned areaSize) -> void* {
        const bool isInside = address >= start && address - start <= areaSize && size <= areaSize - (address - start);
        return area && isInside ? area + (address - start) : nullptr;
    };
    void* found = find(main, kMainMemory, kMainMemorySize);
    return found ? found : find(video, kVideoMemory, kVideoMemorySize);
}

} // namespace Imamura
