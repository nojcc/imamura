#include "viewer/viewer.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <iterator>

#include "imamura/video.h"
#include "viewer/font.h"

namespace Textures {
namespace {

using namespace Imamura;

struct Color {
    int red;
    int green;
    int blue;
};

constexpr Color kBackground{22, 24, 32};
constexpr Color kWhite{240, 240, 240};
constexpr Color kGrey{130, 135, 150};
constexpr Color kLit{255, 200, 60};
constexpr Color kBlue{90, 170, 255};
constexpr Color kChecks[2] = {{88, 88, 88}, {136, 136, 136}};
constexpr int kCheckSize = 8;

constexpr int kLargestScale = 30;
constexpr float kSpeed = 6; // how many pixels of the screen a frame moves the texture

// A button that is held counts as pressed again after so many frames, and then every few.
constexpr int kRepeatStart = 24;
constexpr int kRepeatEvery = 4;

// The small picture of the whole texture has to fit here.
constexpr int kOverviewX = 8;
constexpr int kOverviewY = 56;
constexpr int kOverviewSize = 160;

constexpr int kCharacterWidth = 6;
constexpr int kLineLength = (kTouchWidth - 16) / kCharacterWidth;

class Canvas {
  public:
    Canvas(std::vector<unsigned char>& pixels, int width) : pixels(pixels), width(width) {}

    void Set(int x, int y, const Color& color) {
        const int height = static_cast<int>(pixels.size()) / 4 / width;
        if (x >= 0 && x < width && y >= 0 && y < height) {
            unsigned char* pixel = &pixels[(static_cast<std::size_t>(y) * width + x) * 4];
            pixel[0] = static_cast<unsigned char>(color.red);
            pixel[1] = static_cast<unsigned char>(color.green);
            pixel[2] = static_cast<unsigned char>(color.blue);
        }
    }

    void Clear(const Color& color) {
        for (int i = 0; i < static_cast<int>(pixels.size()) / 4; i++) {
            Set(i % width, i / width, color);
        }
    }

    void Frame(int left, int top, int frameWidth, int frameHeight, const Color& color) {
        for (int x = left; x < left + frameWidth; x++) {
            Set(x, top, color);
            Set(x, top + frameHeight - 1, color);
        }
        for (int y = top; y < top + frameHeight; y++) {
            Set(left, y, color);
            Set(left + frameWidth - 1, y, color);
        }
    }

    void Text(int x, int y, const std::string& text, const Color& color) {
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

  private:
    std::vector<unsigned char>& pixels;
    int width;
};

// The end of a text that is too long for the lines it has, because that is what tells names apart.
std::string Shorten(const std::string& text, int length) {
    const int size = static_cast<int>(text.size());
    return size <= length ? text : ".." + text.substr(size - length + 2);
}

} // namespace

Viewer::Viewer(Collection& collection, int index)
    : collection(collection), top(kTopWidth * kTopHeight * 4), touch(kTouchWidth * kTouchHeight * 4) {
    Select(index);
}

void Viewer::RunFrame() {
    ReadInput();
    DrawTop();
    DrawTouch();
    ShowImages(top.data(), touch.data());
}

// Whether the button was pressed, or has been held long enough to count again.
bool Viewer::IsAsked(unsigned int button) const {
    const int frames = heldFrames[std::countr_zero(button)];
    return (pad.pressed & button) || (frames >= kRepeatStart && (frames - kRepeatStart) % kRepeatEvery == 0);
}

void Viewer::ReadInput() {
    ReadPad(&pad);
    for (int bit = 0; bit < 32; bit++) {
        const bool isHeld = pad.held >> bit & 1;
        const bool isPressed = pad.pressed >> bit & 1;
        heldFrames[bit] = isHeld && !isPressed ? heldFrames[bit] + 1 : 0;
    }

    const int change = IsAsked(kPadRight) - IsAsked(kPadLeft) + 100 * (IsAsked(kPadR) - IsAsked(kPadL));
    if (change != 0) {
        Select(index + change);
    }
    if (const int files = IsAsked(kPadDown) - IsAsked(kPadUp); files != 0) {
        SelectFile(files);
    }
    if (pad.pressed & kPadB) {
        SelectLevel((level + 1) % collection.Get(index).texture.levels);
    }
    if (pad.pressed & kPadA) {
        mode = static_cast<Mode>((mode + 1) % kModeCount);
    }
    scale = std::clamp(scale + IsAsked(kPadX) - IsAsked(kPadY), 1, kLargestScale);

    const float speed = kSpeed / static_cast<float>(kCirclePadRange * scale);
    centerX += static_cast<float>(pad.x) * speed;
    centerY -= static_cast<float>(pad.y) * speed;

    TouchState state;
    ReadTouch(&state);
    const Area area = GetOverview();
    if (state.isTouched && state.x >= area.x && state.x < area.x + area.width && state.y >= area.y &&
        state.y < area.y + area.height) {
        centerX = (static_cast<float>(state.x - area.x) + 0.5f) * static_cast<float>(width) /
                  static_cast<float>(area.width);
        centerY = (static_cast<float>(state.y - area.y) + 0.5f) * static_cast<float>(height) /
                  static_cast<float>(area.height);
    }
    KeepOnScreen();
}

// Starts again at the other end.
void Viewer::Select(int newIndex) {
    const int count = collection.GetCount();
    index = (newIndex % count + count) % count;
    SelectLevel(0);
}

void Viewer::SelectFile(int change) {
    const int count = collection.GetFileCount();
    const int file = (collection.Get(index).file + change + count) % count;
    Select(collection.GetFile(file).first);
}

void Viewer::SelectLevel(int newLevel) {
    level = newLevel;
    const Assets::Texture& texture = collection.Get(index).texture;
    width = texture.width >> level;
    height = texture.height >> level;
    pixels = collection.Decode(index, level);
    scale = std::clamp(std::min(kTopWidth / width, kTopHeight / height), 1, kLargestScale);
    centerX = static_cast<float>(width) / 2;
    centerY = static_cast<float>(height) / 2;
}

// A side that fits is in the middle; one that does not fills the screen.
void Viewer::KeepOnScreen() {
    const auto keep = [&](float center, int side, int screen) {
        const float half = static_cast<float>(screen) / static_cast<float>(2 * scale);
        const float size = static_cast<float>(side);
        return size <= 2 * half ? size / 2 : std::clamp(center, half, size - half);
    };
    centerX = keep(centerX, width, kTopWidth);
    centerY = keep(centerY, height, kTopHeight);
}

int Viewer::GetLeft() const {
    return static_cast<int>(std::lround(kTopWidth / 2 - centerX * static_cast<float>(scale)));
}

int Viewer::GetTop() const {
    return static_cast<int>(std::lround(kTopHeight / 2 - centerY * static_cast<float>(scale)));
}

Viewer::Area Viewer::GetOverview() const {
    const int longer = std::max(width, height);
    Area area{0, 0, width, height};
    if (longer <= kOverviewSize) {
        area.width *= kOverviewSize / longer;
        area.height *= kOverviewSize / longer;
    } else {
        area.width = std::max(1, width * kOverviewSize / longer);
        area.height = std::max(1, height * kOverviewSize / longer);
    }
    area.x = kOverviewX + (kOverviewSize - area.width) / 2;
    area.y = kOverviewY + (kOverviewSize - area.height) / 2;
    return area;
}

namespace {

// The colour of a pixel of the texture at a place on a screen, which decides what shows through it.
Color Mix(const unsigned char* pixel, bool showsColor, bool showsAlpha, int x, int y) {
    const int alpha = pixel[3];
    if (!showsColor) {
        return {alpha, alpha, alpha};
    }
    const Color color{pixel[0], pixel[1], pixel[2]};
    if (!showsAlpha) {
        return color;
    }
    const Color& back = kChecks[(x / kCheckSize + y / kCheckSize) % 2];
    const auto mix = [&](int front, int behind) { return (front * alpha + behind * (255 - alpha) + 127) / 255; };
    return {mix(color.red, back.red), mix(color.green, back.green), mix(color.blue, back.blue)};
}

} // namespace

void Viewer::DrawTop() {
    Canvas canvas(top, kTopWidth);
    canvas.Clear(kBackground);
    if (pixels.empty()) {
        canvas.Text(8, 8, "This texture can no longer be read.", kWhite);
        return;
    }
    const int left = GetLeft();
    const int upper = GetTop();
    for (int y = std::max(0, upper); y < std::min(kTopHeight, upper + height * scale); y++) {
        for (int x = std::max(0, left); x < std::min(kTopWidth, left + width * scale); x++) {
            const std::size_t pixel = static_cast<std::size_t>((y - upper) / scale) * width + (x - left) / scale;
            canvas.Set(x, y, Mix(&pixels[pixel * 4], mode != kAlphaAlone, mode != kColorAlone, x, y));
        }
    }
}

void Viewer::DrawTouch() {
    const Collection::Entry& entry = collection.Get(index);
    const Collection::File& file = collection.GetFile(entry.file);
    const Assets::Texture& texture = entry.texture;
    Canvas canvas(touch, kTouchWidth);
    canvas.Clear(kBackground);

    const std::string path = Shorten(file.path, 2 * kLineLength);
    canvas.Text(8, 8, path.substr(0, kLineLength), kBlue);
    if (path.size() > kLineLength) {
        canvas.Text(8, 18, path.substr(kLineLength), kBlue);
    }
    canvas.Text(8, 32, texture.name.empty() ? "(no name)" : Shorten(texture.name, kLineLength), kWhite);

    const Area area = GetOverview();
    if (!pixels.empty()) {
        for (int y = 0; y < area.height; y++) {
            for (int x = 0; x < area.width; x++) {
                const std::size_t pixel =
                    static_cast<std::size_t>(y * height / area.height) * width + x * width / area.width;
                canvas.Set(area.x + x, area.y + y,
                           Mix(&pixels[pixel * 4], mode != kAlphaAlone, mode != kColorAlone, x, y));
            }
        }
    }
    canvas.Frame(area.x - 1, area.y - 1, area.width + 2, area.height + 2, kGrey);
    if (width * scale > kTopWidth || height * scale > kTopHeight) {
        // The part that is on the top screen
        const auto find = [&](int start, int screen, int side, int length, int& from, int& size) {
            const int first = std::max(0, -start) * length / (side * scale);
            const int last = std::min(side * scale, screen - start) * length / (side * scale);
            from = first;
            size = std::max(2, last - first);
        };
        Area part{};
        find(GetLeft(), kTopWidth, width, area.width, part.x, part.width);
        find(GetTop(), kTopHeight, height, area.height, part.y, part.height);
        canvas.Frame(area.x + part.x, area.y + part.y, part.width, part.height, kLit);
    }

    constexpr int kColumn = kOverviewX + kOverviewSize + 10;
    constexpr const char* kModes[kModeCount] = {"colour with alpha", "colour alone", "alpha alone"};
    const std::string facts[] = {
        std::to_string(width) + " x " + std::to_string(height),
        GetTextureFormatName(texture.format),
        "level " + std::to_string(level + 1) + " of " + std::to_string(texture.levels),
        std::to_string(GetTextureSize(texture.format, width, height)) + " bytes",
        "scale " + std::to_string(scale),
        kModes[mode],
    };
    int y = kOverviewY;
    for (const std::string& fact : facts) {
        canvas.Text(kColumn, y, fact, kWhite);
        y += 11;
    }
    y += 12;
    for (const char* help : {"arrows  texture, file", "Q E     100 back, on", "W A S D move", "I U     size",
                             "K       alpha", "J       level"}) {
        canvas.Text(kColumn, y, help, kGrey);
        y += 11;
    }
    canvas.Text(8, 226, "texture " + std::to_string(index + 1) + " of " + std::to_string(collection.GetCount()) + ", " +
                            std::to_string(index - file.first + 1) + " of " + std::to_string(file.count) +
                            " in the file", kWhite);
}

} // namespace Textures
