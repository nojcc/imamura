// Places in the graphics memory
#pragma once

namespace Imamura::Graphics {

struct MemoryRange {
    unsigned address;
    unsigned size;
};

inline bool Overlap(const MemoryRange& a, const MemoryRange& b) {
    return a.address < b.address ? b.address - a.address < a.size : a.address - b.address < b.size;
}

} // namespace Imamura::Graphics
