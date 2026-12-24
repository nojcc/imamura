// The little-endian numbers of the game's files. The caller checks that they are inside the data.
#pragma once

#include <cstdint>
#include <string_view>

namespace Assets {

inline std::uint32_t Read16(std::string_view data, std::size_t offset) {
    return static_cast<std::uint8_t>(data[offset]) | std::uint32_t{static_cast<std::uint8_t>(data[offset + 1])} << 8;
}

inline std::uint32_t Read32(std::string_view data, std::size_t offset) {
    return Read16(data, offset) | Read16(data, offset + 2) << 16;
}

// Whether count bytes from offset on are inside the data.
inline bool Contains(std::string_view data, std::uint64_t offset, std::uint64_t count) {
    return offset <= data.size() && count <= data.size() - offset;
}

} // namespace Assets
