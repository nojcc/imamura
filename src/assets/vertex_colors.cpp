#include "assets/vertex_colors.h"

#include "assets/bytes.h"

namespace Assets {

std::string ReadVertexColors(std::string_view data, std::string_view& colors) {
    constexpr std::size_t kHeaderSize = 0x10; // the magic, the size of all of it, and how many colours there are
    if (data.size() < kHeaderSize || !data.starts_with("colb")) {
        return "it has no colours";
    }
    const std::size_t size = data.size() - kHeaderSize;
    if (Read32(data, 4) != data.size() || size % 4 != 0 || Read32(data, 8) != size / 4) {
        return "its size is not the one it gives";
    }
    colors = data.substr(kHeaderSize);
    return "";
}

} // namespace Assets
