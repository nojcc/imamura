// The panel's own letters: strokes of a round pen, so they are sharp at every size.
#pragma once

#include <string_view>
#include <vector>

namespace Imamura::Keyboard {

struct Color {
    unsigned char red;
    unsigned char green;
    unsigned char blue;
};

// 4 bytes a pixel, along the rows from the top left
struct Image {
    int width = 0;
    int height = 0;
    std::vector<unsigned char> pixels;
};

// Whether there is a letter for it. The space counts.
bool HasLetter(char16_t character);

// The size is the height of a capital in pixels, and y is the line they stand on. What has no letter is drawn as a box.
float GetTextWidth(std::u16string_view text, float size);
void DrawText(Image& image, float x, float y, float size, std::u16string_view text, Color color);

// A rectangle with round corners
void DrawBox(Image& image, float x, float y, float width, float height, float radius, Color color);

} // namespace Imamura::Keyboard
