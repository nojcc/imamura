#include "assets/compression.h"

#include "assets/bytes.h"

namespace Assets {
namespace {

using namespace std::string_view_literals;

// The header: the magic, a word the game does not need, the size unpacked and the size packed.
constexpr std::string_view kMagic = "LzS\1"sv;
constexpr std::size_t kHeaderSize = 0x10;
// What was unpacked last. It starts with zeros, and the first byte goes to kWindowStart.
constexpr std::size_t kWindowSize = 0x1000;
constexpr std::size_t kWindowStart = 0xFEE;
constexpr std::size_t kLongestCopy = 18;

} // namespace

bool IsPacked(std::string_view data) {
    return data.starts_with(kMagic);
}

std::string Unpack(std::string_view data, std::string& result) {
    result.clear();
    if (!IsPacked(data) || data.size() < kHeaderSize) {
        return "it is not a packed file";
    }
    const std::size_t size = Read32(data, 0x08);
    data.remove_prefix(kHeaderSize);
    // Two bytes give the longest copy, so more than that cannot be in there.
    if (size > data.size() * kLongestCopy / 2) {
        return "its size is damaged";
    }
    result.reserve(size);
    char window[kWindowSize] = {};
    std::size_t next = kWindowStart;
    const auto put = [&](char value) {
        result += value;
        window[next] = value;
        next = (next + 1) % kWindowSize;
    };
    unsigned flags = 0;
    int flagCount = 0;
    std::size_t at = 0;
    while (result.size() < size) {
        if (flagCount == 0) {
            if (at >= data.size()) {
                return "it is cut short";
            }
            flags = static_cast<unsigned char>(data[at++]);
            flagCount = 8;
        }
        const bool isLiteral = flags & 1;
        flags >>= 1;
        flagCount--;
        if (!Contains(data, at, isLiteral ? 1 : 2)) {
            return "it is cut short";
        }
        if (isLiteral) {
            put(data[at++]);
            continue;
        }
        const unsigned copy = Read16(data, at);
        at += 2;
        const std::size_t from = (copy & 0xFF) | (copy >> 4 & 0xF00);
        const std::size_t length = (copy >> 8 & 0xF) + 3;
        if (length > size - result.size()) {
            return "it unpacks to more than its size";
        }
        for (std::size_t i = 0; i < length; i++) {
            put(window[(from + i) % kWindowSize]);
        }
    }
    return "";
}

} // namespace Assets
