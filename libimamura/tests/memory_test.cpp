#include "imamura/memory.h"

#include <cstdint>
#include <cstring>
#include <utility>

#include "test.h"

using namespace Imamura;

static unsigned char* At(unsigned address) {
    return static_cast<unsigned char*>(GetGraphicsMemory(address, 1));
}

static void Areas() {
    for (const auto& [start, size] : {std::pair{0x18000000u, 0x600000u}, std::pair{0x20000000u, 0x8000000u}}) {
        for (const unsigned offset : {0u, 1u, size / 2 + 3, size - 1}) {
            unsigned char* memory = At(start + offset);
            CHECK(memory && *memory == 0 && GetGraphicsAddress(memory) == start + offset);
        }
        // Nothing in front of it, and nothing behind it but the end itself
        CHECK(!GetGraphicsMemory(start - 1, 1) && !GetGraphicsMemory(start - 1, 0));
        CHECK(GetGraphicsMemory(start, size) && !GetGraphicsMemory(start, size + 1));
        CHECK(!GetGraphicsMemory(start + size - 3, 4) && !GetGraphicsMemory(start + 4, 0xFFFFFFFF));
        void* end = GetGraphicsMemory(start + size, 0);
        CHECK(end && GetGraphicsAddress(end) == start + size);
        CHECK(!GetGraphicsMemory(start + size, 1) && !GetGraphicsMemory(start + size + 1, 0));
    }
    // What is written stays, and in its own place.
    std::memcpy(GetGraphicsMemory(kMainMemory + 0x123450, 8), "vertices", 8);
    CHECK(std::memcmp(GetGraphicsMemory(kMainMemory + 0x123454, 4), "ices", 4) == 0);
    CHECK(*At(kVideoMemory + 0x123450) == 0);
}

static void Pointers() {
    CHECK(GetGraphicsAddress(nullptr) == 0 && !GetGraphicsMemory(0, 0));
    int other = 0;
    CHECK(GetGraphicsAddress(&other) == 0);
    unsigned char* start = At(kVideoMemory);
    CHECK(GetGraphicsAddress(start - 1) == 0);
    // The lower half of its address is as if it were inside.
    if constexpr (sizeof(std::uintptr_t) > 4) {
        const std::uintptr_t far = reinterpret_cast<std::uintptr_t>(start) + (std::uintptr_t{1} << 31 << 1);
        CHECK(GetGraphicsAddress(reinterpret_cast<void*>(far)) == 0);
    }
    // Between the areas
    CHECK(GetGraphicsAddress(start + kVideoMemorySize) == 0x18600000);
    CHECK(GetGraphicsAddress(start + kVideoMemorySize + 1) == 0);
    CHECK(At(kMainMemory) - start == kMainMemory - kVideoMemory);
    CHECK(GetGraphicsAddress(At(kMainMemory) - 1) == 0);
    CHECK(GetGraphicsAddress(At(kMainMemory) + kMainMemorySize + 1) == 0);
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"areas", Areas}, {"pointers", Pointers}};
    return RunCase(cases, argc, argv);
}
