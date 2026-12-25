#include "drawing/canvas.h"

#include <algorithm>
#include <cstddef>
#include <iterator>

#include "drawing/font.h"

namespace Drawing {

void Canvas::Set(int x, int y, const Color& color) {
    const int height = static_cast<int>(pixels.size()) / 4 / width;
    if (x >= 0 && x < width && y >= 0 && y < height) {
        unsigned char* pixel = &pixels[(static_cast<std::size_t>(y) * width + x) * 4];
        pixel[0] = static_cast<unsigned char>(color.red);
        pixel[1] = static_cast<unsigned char>(color.green);
        pixel[2] = static_cast<unsigned char>(color.blue);
    }
}

void Canvas::Clear(const Color& color) {
    for (int i = 0; i < static_cast<int>(pixels.size()) / 4; i++) {
        Set(i % width, i / width, color);
    }
}

void Canvas::Frame(int left, int top, int frameWidth, int frameHeight, const Color& color) {
    for (int x = left; x < left + frameWidth; x++) {
        Set(x, top, color);
        Set(x, top + frameHeight - 1, color);
    }
    for (int y = top; y < top + frameHeight; y++) {
        Set(left, y, color);
        Set(left + frameWidth - 1, y, color);
    }
}

void Canvas::Text(int x, int y, const std::string& text, const Color& color) {
    for (const char character : text) {
        const Glyph* glyph = std::ranges::find(kGlyphs, character, &Glyph::character);
        if (glyph == std::end(kGlyphs)) {
            glyph = kGlyphs;
        }
        for (int i = 0; i < 5 * static_cast<int>(std::size(glyph->rows)); i++) {
            if (glyph->rows[i / 5] >> (4 - i % 5) & 1) {
                Set(x + i % 5, y + i / 5, color);
            }
        }
        x += kCharacterWidth;
    }
}

std::string Shorten(const std::string& text, int length) {
    const int size = static_cast<int>(text.size());
    return size <= length ? text : ".." + text.substr(size - length + 2);
}

} // namespace Drawing
