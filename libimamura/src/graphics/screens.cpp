#include <cstddef>
#include <cstdio>
#include <iterator>
#include <vector>

#include "graphics/service.h"
#include "imamura/memory.h"
#include "imamura/video.h"
#include "video/texture.h"

namespace Imamura::Graphics {
namespace {

struct Form {
    TextureFormat format;
    unsigned bytesPerPixel;
};

// By the numbers the screens have for them, which are not those of textures
constexpr Form kForms[] = {{kRgba8, 4}, {kRgb8, 3}, {kRgb565, 2}, {kRgba5551, 2}, {kRgba4, 2}};

} // namespace

void ShowPicture(int screen, const ScreenPicture& picture) {
    const int width = screen == 0 ? kTopWidth : kTouchWidth;
    const int height = screen == 0 ? kTopHeight : kTouchHeight;
    const unsigned number = picture.format & 7;
    const Form form = number < std::size(kForms) ? kForms[number] : Form{};
    // The rows of the picture are the columns of the screen, from the bottom up.
    const unsigned long long size =
        static_cast<unsigned long long>(picture.rowSize) * (width - 1) + form.bytesPerPixel * height;
    const auto* memory = static_cast<const unsigned char*>(
        form.bytesPerPixel && size <= kMainMemorySize
            ? GetProgramMemory(picture.leftAddress, static_cast<unsigned>(size)) : nullptr);
    if (!memory) {
        std::fprintf(stderr, "A screen has no picture at 0x%08X with rows of %u bytes in format %u\n",
                     picture.leftAddress, picture.rowSize, number);
        return;
    }
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width * height * 4));
    for (int x = 0; x < width; x++) {
        const unsigned char* pixel = memory + static_cast<std::size_t>(picture.rowSize) * x;
        for (int y = height - 1; y >= 0; y--) {
            Video::DecodePixel(form.format, pixel, &pixels[(y * width + x) * 4]);
            pixel += form.bytesPerPixel;
        }
    }
    ShowImages(screen == 0 ? pixels.data() : nullptr, screen == 0 ? nullptr : pixels.data());
}

} // namespace Imamura::Graphics
