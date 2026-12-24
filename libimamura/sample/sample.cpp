// Shows both screens, what the input does and a tone, to check the library by hand.
//
// It uses nothing but the library. Its own thread draws the screens, once a frame, while the main thread updates the
// window.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "font.h"
#include "imamura/audio.h"
#include "imamura/input.h"
#include "imamura/os.h"
#include "imamura/video.h"

using namespace Imamura;

namespace {

struct Color {
    unsigned char red;
    unsigned char green;
    unsigned char blue;
};

constexpr Color kWhite{240, 240, 240};
constexpr Color kGrey{110, 115, 130};
constexpr Color kDark{40, 43, 54};
constexpr Color kLit{255, 200, 60};
constexpr Color kBlue{90, 170, 255};

constexpr const char* kUsage =
    "usage: imamura_sample [--map FILE] [--frames COUNT] [--image FILE]\n"
    "  --map FILE      use the input table in FILE, which is written first if it does not exist\n"
    "  --frames COUNT  end after so many frames\n"
    "  --image FILE    save what the window shows at the end as a PNG file\n";

class Canvas {
public:
    Canvas(int width, int height) : width_(width), height_(height), pixels_(width * height * 4) {}

    const unsigned char* GetPixels() const { return pixels_.data(); }

    void Set(int x, int y, Color color) {
        if (x >= 0 && x < width_ && y >= 0 && y < height_) {
            unsigned char* pixel = &pixels_[(y * width_ + x) * 4];
            pixel[0] = color.red;
            pixel[1] = color.green;
            pixel[2] = color.blue;
        }
    }

    void Fill(int left, int top, int width, int height, Color color) {
        for (int y = top; y < top + height; y++) {
            for (int x = left; x < left + width; x++) {
                Set(x, y, color);
            }
        }
    }

    void Frame(int left, int top, int width, int height, Color color) {
        Fill(left, top, width, 1, color);
        Fill(left, top + height - 1, width, 1, color);
        Fill(left, top, 1, height, color);
        Fill(left + width - 1, top, 1, height, color);
    }

    void Line(float x1, float y1, float x2, float y2, Color color) {
        const int steps = std::max(1, static_cast<int>(std::max(std::fabs(x2 - x1), std::fabs(y2 - y1))));
        for (int i = 0; i <= steps; i++) {
            const float part = static_cast<float>(i) / static_cast<float>(steps);
            Set(static_cast<int>(std::lround(x1 + (x2 - x1) * part)), static_cast<int>(std::lround(y1 + (y2 - y1) * part)),
                color);
        }
    }

    void Text(int x, int y, const std::string& text, Color color) {
        for (char character : text) {
            const auto glyph = std::find_if(std::begin(kGlyphs), std::end(kGlyphs),
                                            [&](const Glyph& g) { return g.character == character; });
            for (int i = 0; glyph != std::end(kGlyphs) && i < 35; i++) {
                if (glyph->rows[i / 5] >> (4 - i % 5) & 1) {
                    Set(x + i % 5, y + i / 5, color);
                }
            }
            x += 6;
        }
    }

private:
    int width_;
    int height_;
    std::vector<unsigned char> pixels_;
};

struct Button {
    unsigned int bit;
    const char* name;
    int x;
    int y;
};

constexpr Button kButtons[] = {
    {kPadL, "L", 16, 24},         {kPadR, "R", 184, 24},          {kPadX, "X", 160, 48},   {kPadY, "Y", 136, 68},
    {kPadA, "A", 184, 68},        {kPadB, "B", 160, 88},          {kPadUp, "U", 40, 116},  {kPadLeft, "L", 18, 136},
    {kPadRight, "R", 62, 136},    {kPadDown, "D", 40, 156},       {kPadSelect, "SELECT", 100, 136},
    {kPadStart, "START", 156, 136},
};

// The part of the touch screen that plays the tone.
constexpr int kToneLeft = 220;
constexpr int kToneTop = 180;
constexpr int kToneWidth = 80;
constexpr int kToneHeight = 40;

int frameLimit = 0;

std::string Format(const char* format, double a, double b = 0) {
    char text[64];
    std::snprintf(text, sizeof(text), format, a, b);
    return text;
}

void DrawPad(Canvas& canvas, const PadState& pad) {
    for (const Button& button : kButtons) {
        const bool isHeld = pad.held & button.bit;
        const int width = static_cast<int>(std::strlen(button.name)) * 6 + 13;
        canvas.Fill(button.x, button.y, width, 17, isHeld ? kLit : kDark);
        canvas.Frame(button.x, button.y, width, 17, kGrey);
        canvas.Text(button.x + 7, button.y + 5, button.name, isHeld ? kDark : kWhite);
    }
    constexpr int kCenterX = 50;
    constexpr int kCenterY = 78;
    for (int degree = 0; degree < 360; degree += 2) {
        const float angle = static_cast<float>(degree) * 3.14159265f / 180;
        canvas.Set(kCenterX + static_cast<int>(std::lround(28 * std::cos(angle))),
                   kCenterY + static_cast<int>(std::lround(28 * std::sin(angle))), kGrey);
    }
    canvas.Fill(kCenterX + pad.x * 24 / kCirclePadRange - 3, kCenterY - pad.y * 24 / kCirclePadRange - 3, 7, 7,
                pad.x || pad.y ? kLit : kWhite);
    canvas.Text(18, 182, Format("CIRCLE PAD %.0f, %.0f", pad.x, pad.y), kWhite);
}

// A flat box that lies in space the way the 3DS does, seen from behind and a little above. The arrow points ahead.
void DrawMotion(Canvas& canvas, const MotionState& motion) {
    const float* direction = motion.direction;
    const auto line = [&](const float (&from)[3], const float (&to)[3], Color color) {
        float ends[2][2];
        for (int end = 0; end < 2; end++) {
            const float(&point)[3] = end ? to : from;
            float world[3] = {};
            for (int axis = 0; axis < 3; axis++) {
                for (int i = 0; i < 3; i++) {
                    world[i] += point[axis] * direction[axis * 3 + i];
                }
            }
            const float up = world[1] * 0.87f + world[2] * 0.5f;
            const float ahead = world[2] * 0.87f - world[1] * 0.5f;
            const float scale = 200 / (4 + ahead);
            ends[end][0] = 312 - world[0] * scale;
            ends[end][1] = 100 - up * scale;
        }
        canvas.Line(ends[0][0], ends[0][1], ends[1][0], ends[1][1], color);
    };
    constexpr float kX = 1.1f;
    constexpr float kY = 0.12f;
    constexpr float kZ = 0.65f;
    for (float y : {-kY, kY}) {
        const Color color = y > 0 ? kWhite : kGrey;
        line({-kX, y, -kZ}, {kX, y, -kZ}, color);
        line({-kX, y, kZ}, {kX, y, kZ}, color);
        line({-kX, y, -kZ}, {-kX, y, kZ}, color);
        line({kX, y, -kZ}, {kX, y, kZ}, color);
    }
    for (float x : {-kX, kX}) {
        line({x, -kY, -kZ}, {x, kY, -kZ}, kGrey);
        line({x, -kY, kZ}, {x, kY, kZ}, kGrey);
    }
    line({0, kY, -0.3f}, {0, kY, 1.1f}, kLit);
    line({0.2f, kY, 0.85f}, {0, kY, 1.1f}, kLit);
    line({-0.2f, kY, 0.85f}, {0, kY, 1.1f}, kLit);

    constexpr float kDegrees = 180 / 3.14159265f;
    const float left = std::atan2(-direction[2], direction[0]) * kDegrees;
    const float down = std::asin(std::clamp(-direction[7], -1.0f, 1.0f)) * kDegrees;
    canvas.Text(236, 182, Format("LEFT %.0f  DOWN %.0f", std::round(left) + 0.0, std::round(down) + 0.0), kWhite);
}

void DrawTop(Canvas& canvas, const PadState& pad, const MotionState& motion, unsigned long long frame) {
    canvas.Fill(0, 0, kTopWidth, kTopHeight, {22, 24, 32});
    canvas.Frame(0, 0, kTopWidth, kTopHeight, kBlue);
    canvas.Text(16, 8, "TOP SCREEN 400 X 240", kBlue);
    canvas.Text(318, 8, Format("FRAME %.0f", static_cast<double>(frame % 100000)), kGrey);
    DrawPad(canvas, pad);
    DrawMotion(canvas, motion);
    canvas.Text(16, 204, "W A S D CIRCLE PAD   K J I U BUTTONS A B X Y   Q E BUTTONS L R", kGrey);
    canvas.Text(16, 216, "ARROWS D-PAD   RETURN START, LEVELS THE BOX   BACKSPACE SELECT", kGrey);
    canvas.Text(16, 228, "HOLD LEFT SHIFT AND MOVE THE MOUSE TO TURN THE BOX", kGrey);
    // Single pixels, light and dark in turn: they are all the same size if the scaling is sharp.
    for (int i = 0; i < 48; i++) {
        canvas.Set(368 + i % 16, 230 + i / 16, (i + i / 16) % 2 ? kWhite : Color{0, 0, 0});
    }
}

bool IsOnTone(const TouchState& touch) {
    return touch.isTouched && touch.x >= kToneLeft && touch.x < kToneLeft + kToneWidth && touch.y >= kToneTop &&
           touch.y < kToneTop + kToneHeight;
}

void DrawTouch(Canvas& canvas, const TouchState& touch, bool hasTone) {
    canvas.Fill(0, 0, kTouchWidth, kTouchHeight, {30, 26, 34});
    for (int x = 40; x < kTouchWidth; x += 40) {
        canvas.Fill(x, 0, 1, kTouchHeight, kDark);
    }
    for (int y = 40; y < kTouchHeight; y += 40) {
        canvas.Fill(0, y, kTouchWidth, 1, kDark);
    }
    canvas.Frame(0, 0, kTouchWidth, kTouchHeight, kLit);
    canvas.Text(10, 8, "TOUCH SCREEN 320 X 240", kLit);
    canvas.Text(10, 224, "CLICK HERE", kGrey);
    canvas.Fill(kToneLeft, kToneTop, kToneWidth, kToneHeight, hasTone ? kLit : kDark);
    canvas.Frame(kToneLeft, kToneTop, kToneWidth, kToneHeight, kGrey);
    canvas.Text(kToneLeft + 10, kToneTop + 16, "TONE, OR A", hasTone ? kDark : kWhite);
    if (touch.isTouched) {
        canvas.Fill(touch.x, 0, 1, kTouchHeight, kBlue);
        canvas.Fill(0, touch.y, kTouchWidth, 1, kBlue);
        canvas.Text(10, 20, Format("TOUCHED AT %.0f, %.0f", touch.x, touch.y), kWhite);
    }
}

void Run(void*) {
    Canvas top(kTopWidth, kTopHeight);
    Canvas bottom(kTouchWidth, kTouchHeight);
    MotionState motion;
    ReadMotion(&motion);
    SetMotionZeroPlay(true);
    for (int count = 0; frameLimit == 0 || count < frameLimit; count++) {
        const unsigned long long frame = WaitForNextFrame();
        PadState pad;
        TouchState touch;
        ReadPad(&pad);
        ReadTouch(&touch);
        if (pad.pressed & kPadStart) {
            ResetMotion();
            SetMotionZeroPlay(true);
        }
        if (count % 2 == 0) {
            ReadMotion(&motion);
        }
        const bool hasTone = (pad.held & kPadA) || IsOnTone(touch);
        PlayTestTone(hasTone);
        DrawTop(top, pad, motion, frame);
        DrawTouch(bottom, touch, hasTone);
        ShowImages(top.GetPixels(), bottom.GetPixels());
    }
}

void UpdateHost() {
    if (!UpdateWindow()) {
        ExitProgram(0);
    }
}

} // namespace

int main(int argc, char** argv) {
    const char* map = nullptr;
    const char* image = nullptr;
    for (int i = 1; i < argc; i += 2) {
        const std::string option = argv[i];
        const char* value = i + 1 < argc ? argv[i + 1] : nullptr;
        if (option == "--map" && value) {
            map = value;
        } else if (option == "--image" && value) {
            image = value;
        } else if (option == "--frames" && value && std::atoi(value) > 0) {
            frameLimit = std::atoi(value);
        } else {
            std::fputs(kUsage, option == "--help" ? stdout : stderr);
            return option == "--help" ? 0 : 2;
        }
    }
    if (map && !(std::ifstream(map) ? LoadInputMap(map) : SaveInputMap(map))) {
        return 1;
    }
    if (!OpenWindow("libimamura sample")) {
        return 1;
    }
    OpenInput(); // without controllers or sound it is still of use
    OpenSound();
    int code = RunProgram(Run, nullptr, 48, UpdateHost);
    if (image && !SaveWindowImage(image)) {
        code = 1;
    }
    CloseSound();
    CloseInput();
    CloseWindow();
    return code;
}
