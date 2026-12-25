// The little-endian numbers of the game's files.
#pragma once

#include <bit>
#include <cstdint>
#include <string_view>

namespace Assets {

// The caller checks that these two are inside the data.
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

// Throws why a file can't be read. What reads it catches that.
inline void Require(bool condition, const char* error) {
    if (!condition) {
        throw error;
    }
}

// Numbers at offsets that may be wrong. Throws when one is outside the data.
class CheckedBytes {
  public:
    explicit CheckedBytes(std::string_view data) : data(data) {}

    std::string_view Get(std::size_t offset, std::size_t size) const {
        Require(Contains(data, offset, size), "an offset is outside it");
        return data.substr(offset, size);
    }
    unsigned Get8(std::size_t offset) const { return static_cast<unsigned char>(Get(offset, 1)[0]); }
    std::uint32_t Get16(std::size_t offset) const { return Read16(Get(offset, 2), 0); }
    std::uint32_t Get32(std::size_t offset) const { return Read32(Get(offset, 4), 0); }
    int GetSigned8(std::size_t offset) const { return static_cast<std::int8_t>(Get8(offset)); }
    int GetSigned16(std::size_t offset) const { return static_cast<std::int16_t>(Get16(offset)); }
    float GetFloat(std::size_t offset) const { return std::bit_cast<float>(Get32(offset)); }

  protected:
    std::string_view data;
};

} // namespace Assets
