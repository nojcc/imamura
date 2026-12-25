// A picture of a screen that can be drawn and written on without a graphics card.
#pragma once

#include <string>
#include <vector>

namespace Drawing {

struct Color {
    int red;
    int green;
    int blue;
};

constexpr int kCharacterWidth = 6;

class Canvas {
  public:
    // Four bytes a pixel, which must outlive the canvas. The fourth is left alone.
    Canvas(std::vector<unsigned char>& pixels, int width) : pixels(pixels), width(width) {}

    // What is outside the picture is left out.
    void Set(int x, int y, const Color& color);
    void Clear(const Color& color);
    void Frame(int left, int top, int frameWidth, int frameHeight, const Color& color);
    void Text(int x, int y, const std::string& text, const Color& color);

  private:
    std::vector<unsigned char>& pixels;
    int width;
};

// The end of a text that is too long for the lines it has, because that is what tells names apart.
std::string Shorten(const std::string& text, int length);

} // namespace Drawing
