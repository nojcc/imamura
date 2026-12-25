#include "graphics/vertices.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include <utility>

#include "imamura/commands.h"

namespace Imamura::Graphics {
namespace {

constexpr unsigned kArrayCount = 12;
constexpr unsigned kMaximumVertices = 0x100000;

enum class Kind { kInt8, kUint8, kInt16, kFloat };

// Where the values of one attribute are. Those without an array have the same value for every vertex.
struct Attribute {
    const unsigned char* data = nullptr;
    unsigned stride = 0;
    Kind kind = Kind::kInt8;
    int count = 0;
};

unsigned GetSize(Kind kind) {
    return kind == Kind::kFloat ? 4 : kind == Kind::kInt16 ? 2 : 1;
}

unsigned AlignUp(unsigned value, unsigned size) {
    return (value + size - 1) / size * size;
}

float ReadNumber(const unsigned char* data, Kind kind) {
    switch (kind) {
        case Kind::kInt8: return static_cast<signed char>(*data);
        case Kind::kUint8: return *data;
        case Kind::kInt16: {
            std::int16_t value;
            std::memcpy(&value, data, sizeof(value));
            return value;
        }
        default: {
            float value;
            std::memcpy(&value, data, sizeof(value));
            return value;
        }
    }
}

// Finds the arrays of the attributes, for vertices from the first to the last one.
bool FindArrays(const State& state, unsigned first, unsigned last, std::array<Attribute, 16>* attributes) {
    const auto& registers = state.registers;
    const unsigned base = (registers[kVertexBase] & 0x1FFFFFFE) * 8;
    const std::uint64_t kinds = registers[kVertexBase + 1] | std::uint64_t{registers[kVertexBase + 2]} << 32;
    for (unsigned array = 0; array < kArrayCount; array++) {
        const unsigned* values = &registers[kVertexArray0 + 3 * array];
        const std::uint64_t parts = values[1] | std::uint64_t{values[2]} << 32;
        const unsigned stride = values[2] >> 16 & 0xFF;
        const unsigned count = std::min(values[2] >> 28, kArrayCount);
        unsigned offset = 0;
        for (unsigned i = 0; i < count; i++) {
            const unsigned part = parts >> (4 * i) & 0xF;
            if (part >= kArrayCount) { // a gap of 4, 8, 12 or 16 bytes
                offset = AlignUp(offset, 4) + (part - kArrayCount + 1) * 4;
                continue;
            }
            const unsigned description = kinds >> (4 * part) & 0xF;
            Attribute attribute;
            attribute.kind = static_cast<Kind>(description & 3);
            attribute.count = static_cast<int>(description >> 2) + 1;
            attribute.stride = stride;
            const unsigned size = GetSize(attribute.kind) * static_cast<unsigned>(attribute.count);
            offset = AlignUp(offset, GetSize(attribute.kind));
            // The numbers are small enough that only the sum of all could be too large.
            const std::uint64_t start = std::uint64_t{base} + (values[0] & 0xFFFFFFF) + offset;
            const std::uint64_t begin = start + std::uint64_t{first} * stride;
            const std::uint64_t length = std::uint64_t{last - first} * stride + size;
            if (begin > 0xFFFFFFFF || length > 0xFFFFFFFF) {
                return false;
            }
            const void* data = GetGraphicsMemory(static_cast<unsigned>(begin), static_cast<unsigned>(length));
            if (!data) {
                return false;
            }
            attribute.data = static_cast<const unsigned char*>(data);
            (*attributes)[part] = attribute;
            offset += size;
        }
    }
    return true;
}

// Turns strips and fans into separate triangles. In a strip every other triangle is the other way round.
std::vector<unsigned> SeparateTriangles(const std::vector<unsigned>& order, unsigned kind) {
    std::vector<unsigned> indices;
    if (kind != 1 && kind != 2) {
        indices.assign(order.begin(), order.end() - static_cast<std::ptrdiff_t>(order.size() % 3));
        return indices;
    }
    for (std::size_t i = 2; i < order.size(); i++) {
        const unsigned first = kind == 2 ? order[0] : order[i - 2];
        const bool isTurned = kind == 1 && i % 2 != 0;
        indices.insert(indices.end(), {isTurned ? order[i - 1] : first, isTurned ? first : order[i - 1], order[i]});
    }
    return indices;
}

} // namespace

bool ReadVertices(const State& state, bool isIndexed, Vertices* vertices, std::string* error) {
    const auto fail = [&](const char* reason) {
        *error = reason;
        return false;
    };
    const auto& registers = state.registers;
    *vertices = {};
    const unsigned count = registers[kVertexCount];
    if (count > kMaximumVertices) {
        return fail("a draw has too many vertices");
    }
    if (count == 0) {
        return true;
    }

    std::vector<unsigned> order(count);
    if (isIndexed) {
        const unsigned size = registers[kIndices] >> 31 ? 2 : 1;
        const std::uint64_t address =
            std::uint64_t{(registers[kVertexBase] & 0x1FFFFFFE) * 8} + (registers[kIndices] & 0xFFFFFFF);
        const auto* data = static_cast<const unsigned char*>(
            address <= 0xFFFFFFFF ? GetGraphicsMemory(static_cast<unsigned>(address), count * size) : nullptr);
        if (!data) {
            return fail("a draw's indices are not in the graphics memory");
        }
        for (unsigned i = 0; i < count; i++) {
            order[i] = size == 1 ? data[i] : data[2 * i] | static_cast<unsigned>(data[2 * i + 1]) << 8;
        }
    } else {
        for (unsigned i = 0; i < count; i++) {
            order[i] = registers[kFirstVertex] + i;
        }
    }
    const auto [first, last] = std::minmax_element(order.begin(), order.end());
    const unsigned start = *first;
    const unsigned vertexCount = *last - start + 1;
    if (vertexCount > kMaximumVertices) {
        return fail("a draw has too many vertices");
    }
    std::array<Attribute, 16> attributes;
    if (!FindArrays(state, start, *last, &attributes)) {
        return fail("a draw's vertices are not in the graphics memory");
    }

    // Which attribute goes to which input
    const std::uint64_t map = registers[kInputMap] | std::uint64_t{registers[kInputMap + 1]} << 32;
    const unsigned fixedMask = registers[kVertexBase + 2] >> 16 & 0xFFF;
    const unsigned attributeCount = std::min(registers[kVertexBase + 2] >> 28, registers[kInputCount] & 0xF) + 1;
    std::array<int, 16> sources;
    sources.fill(-1);
    for (unsigned i = 0; i < std::min(attributeCount, kArrayCount); i++) {
        const unsigned input = map >> (4 * i) & 0xF;
        sources[input] = static_cast<int>(i);
        vertices->inputs |= 1u << input;
    }

    vertices->count = static_cast<int>(vertexCount);
    vertices->values.reserve(vertexCount * static_cast<std::size_t>(std::popcount(vertices->inputs)));
    for (unsigned vertex = 0; vertex < vertexCount; vertex++) {
        for (int source : sources) {
            if (source < 0) {
                continue;
            }
            const Attribute& attribute = attributes[source];
            if (fixedMask >> source & 1 || !attribute.data) {
                vertices->values.push_back(state.fixedAttributes[source]);
                continue;
            }
            Vector value{0, 0, 0, 1};
            const unsigned char* data = attribute.data + std::size_t{vertex} * attribute.stride;
            for (int i = 0; i < attribute.count; i++) {
                value[i] = ReadNumber(data + static_cast<unsigned>(i) * GetSize(attribute.kind), attribute.kind);
            }
            vertices->values.push_back(value);
        }
    }
    for (unsigned& index : order) {
        index -= start;
    }
    vertices->indices = SeparateTriangles(order, registers[kTriangles] >> 8 & 3);
    return true;
}

void SeparateVertices(Vertices* vertices) {
    const auto size = static_cast<std::size_t>(std::popcount(vertices->inputs));
    std::vector<Vector> values;
    values.reserve(vertices->indices.size() * size);
    for (unsigned& index : vertices->indices) {
        const auto first = vertices->values.begin() + static_cast<std::ptrdiff_t>(index * size);
        values.insert(values.end(), first, first + static_cast<std::ptrdiff_t>(size));
        index = static_cast<unsigned>(&index - vertices->indices.data());
    }
    vertices->values = std::move(values);
    vertices->count = static_cast<int>(vertices->indices.size());
}

} // namespace Imamura::Graphics
