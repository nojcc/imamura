// Reads the vertices of a draw from the graphics memory. Nothing here draws.
#pragma once

#include <string>
#include <vector>

#include "graphics/list.h"

namespace Imamura::Graphics {

struct MemoryRange {
    unsigned address;
    unsigned size;
};

struct Vertices {
    unsigned inputs = 0;             // a bit for each of the vertex program's 16 inputs that gets a value
    int count = 0;
    std::vector<Vector> values;      // for each vertex, the inputs above from the lowest one up
    std::vector<unsigned> indices;   // three for each triangle
    std::vector<MemoryRange> memory; // where all of this was read
};

// The numbers that say where a draw's vertices are and how to read them. Draws with the same numbers have the same
// vertices, as long as the memory stays as it is.
std::vector<unsigned> DescribeVertices(const State& state, bool isIndexed);

// Unpacks every kind of vertex into the same form, and every kind of triangles into separate ones. False, with the
// reason, when a part is not in the graphics memory.
bool ReadVertices(const State& state, bool isIndexed, Vertices* vertices, std::string* error);

// Gives each triangle three vertices of its own, one after the other.
void SeparateVertices(Vertices* vertices);

} // namespace Imamura::Graphics
