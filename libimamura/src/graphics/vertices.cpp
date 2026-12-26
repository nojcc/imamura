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

unsigned GetSize(Kind kind) {
    return kind == Kind::kFloat ? 4 : kind == Kind::kInt16 ? 2 : 1;
}

// Where the numbers of one attribute are. Those without an array have the same ones for every vertex.
struct Attribute {
    bool hasArray = false;
    std::uint64_t address = 0; // of the first vertex's
    unsigned stride = 0;
    Kind kind = Kind::kInt8;
    unsigned count = 0;
};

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

unsigned GetBase(const State& state) {
    return (state.registers[kVertexBase] & 0x1FFFFFFE) * 8;
}

std::uint64_t GetIndexAddress(const State& state) {
    return std::uint64_t{GetBase(state)} + (state.registers[kIndices] & 0xFFFFFFF);
}

struct Layout {
    std::array<Attribute, kArrayCount> attributes;
    const char* problem = nullptr; // why the draw can't be read
};

// The game gives every attribute an array of its own, so others are refused. See docs/graphics.md.
Layout ReadLayout(const State& state) {
    Layout layout;
    const unsigned lowKinds = state.registers[kVertexBase + 1];
    const unsigned highKinds = state.registers[kVertexBase + 2] & 0xFFFF;
    const unsigned fixed = state.registers[kVertexBase + 2] >> 16 & 0xFFF;
    for (unsigned array = 0; array < kArrayCount; array++) {
        const unsigned start = state.registers[kVertexArray0 + 3 * array];
        const unsigned number = state.registers[kVertexArray0 + 3 * array + 1];
        const unsigned form = state.registers[kVertexArray0 + 3 * array + 2];
        const unsigned attributeCount = form >> 28;
        if (attributeCount == 0) {
            continue;
        }
        if (attributeCount > 1) {
            layout.problem = "an array of vertices has several attributes";
        } else if (number >= kArrayCount) {
            layout.problem = "an array of vertices is for no attribute";
        } else if (layout.attributes[number].hasArray || fixed >> number & 1) {
            layout.problem = "an attribute of the vertices is given twice";
        }
        if (layout.problem) {
            break;
        }
        const unsigned kind = (number < 8 ? lowKinds >> 4 * number : highKinds >> 4 * (number - 8)) & 0xF;
        layout.attributes[number] = {.hasArray = true,
                                     .address = std::uint64_t{GetBase(state)} + start,
                                     .stride = form >> 16 & 0xFFF,
                                     .kind = static_cast<Kind>(kind & 3),
                                     .count = (kind >> 2) + 1};
    }
    return layout;
}

// Which attribute goes to each input of the vertex program, or -1
std::array<int, 16> FindSources(const State& state) {
    const auto& registers = state.registers;
    const std::uint64_t map = registers[kInputMap] | std::uint64_t{registers[kInputMap + 1]} << 32;
    const unsigned count = std::min(registers[kVertexBase + 2] >> 28, registers[kInputCount] & 0xF) + 1;
    std::array<int, 16> sources;
    sources.fill(-1);
    for (unsigned i = 0; i < std::min(count, kArrayCount); i++) {
        sources[map >> (4 * i) & 0xF] = static_cast<int>(i);
    }
    return sources;
}

unsigned GetTriangleKind(const State& state) {
    return state.registers[kTriangles] >> 8 & 3;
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

std::vector<unsigned> DescribeVertices(const State& state, bool isIndexed) {
    const auto low = [](std::uint64_t number) { return static_cast<unsigned>(number); };
    const std::uint64_t indices = GetIndexAddress(state);
    std::vector<unsigned> numbers = {isIndexed, GetTriangleKind(state), state.registers[kVertexCount]};
    if (isIndexed) {
        numbers.insert(numbers.end(), {state.registers[kIndices] >> 31, low(indices), low(indices >> 32)});
    } else {
        numbers.push_back(state.registers[kFirstVertex]);
    }
    const Layout layout = ReadLayout(state);
    numbers.push_back(layout.problem != nullptr);
    const std::array<int, 16> sources = FindSources(state);
    for (unsigned input = 0; input < sources.size(); input++) {
        if (sources[input] < 0) {
            continue;
        }
        const Attribute& attribute = layout.attributes[sources[input]];
        numbers.insert(numbers.end(), {input, attribute.hasArray});
        if (attribute.hasArray) {
            numbers.insert(numbers.end(), {low(attribute.address), low(attribute.address >> 32), attribute.stride,
                                           static_cast<unsigned>(attribute.kind), attribute.count});
        } else {
            for (float number : state.fixedAttributes[sources[input]]) {
                numbers.push_back(std::bit_cast<unsigned>(number));
            }
        }
    }
    return numbers;
}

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

    // Null when it is not all in the graphics memory
    const auto find = [&](std::uint64_t address, std::uint64_t size) -> const unsigned char* {
        if (address > 0xFFFFFFFF || size > 0xFFFFFFFF) {
            return nullptr;
        }
        const MemoryRange range{static_cast<unsigned>(address), static_cast<unsigned>(size)};
        vertices->memory.push_back(range);
        return static_cast<const unsigned char*>(GetGraphicsMemory(range.address, range.size));
    };
    std::vector<unsigned> order(count);
    if (isIndexed) {
        const unsigned size = registers[kIndices] >> 31 ? 2 : 1;
        const unsigned char* data = find(GetIndexAddress(state), std::uint64_t{count} * size);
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

    const Layout layout = ReadLayout(state);
    if (layout.problem) {
        return fail(layout.problem);
    }
    const std::array<Attribute, kArrayCount>& attributes = layout.attributes;
    const std::array<int, 16> sources = FindSources(state);
    std::array<const unsigned char*, kArrayCount> arrays{};
    for (unsigned input = 0; input < sources.size(); input++) {
        if (sources[input] < 0) {
            continue;
        }
        vertices->inputs |= 1u << input;
        const Attribute& attribute = attributes[sources[input]];
        if (attribute.hasArray) {
            const unsigned size = GetSize(attribute.kind) * attribute.count;
            arrays[sources[input]] = find(attribute.address + std::uint64_t{start} * attribute.stride,
                                          std::uint64_t{vertexCount - 1} * attribute.stride + size);
            if (!arrays[sources[input]]) {
                return fail("a draw's vertices are not in the graphics memory");
            }
        }
    }

    vertices->count = static_cast<int>(vertexCount);
    vertices->values.reserve(vertexCount * static_cast<std::size_t>(std::popcount(vertices->inputs)));
    for (unsigned vertex = 0; vertex < vertexCount; vertex++) {
        for (int source : sources) {
            if (source < 0) {
                continue;
            }
            const Attribute& attribute = attributes[source];
            if (!attribute.hasArray) {
                vertices->values.push_back(state.fixedAttributes[source]);
                continue;
            }
            Vector value{0, 0, 0, 1};
            const unsigned char* data = arrays[source] + std::size_t{vertex} * attribute.stride;
            for (unsigned i = 0; i < attribute.count; i++) {
                value[i] = ReadNumber(data + i * GetSize(attribute.kind), attribute.kind);
            }
            vertices->values.push_back(value);
        }
    }
    for (unsigned& index : order) {
        index -= start;
    }
    vertices->indices = SeparateTriangles(order, GetTriangleKind(state));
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
