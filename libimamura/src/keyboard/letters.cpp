#include "keyboard/letters.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <numbers>

namespace Imamura::Keyboard {
namespace {

// Capitals reach from 0 down to 6, small letters start at 2, and tails end at 8. "L x y x y ..." draws lines from point
// to point, and "A x y width height from to" a part of an ellipse around a point, given by its half axes and by angles
// in degrees: 0 is right and 90 down. A line from a point to itself is a dot.
struct Drawing {
    char16_t character;
    float width;
    const char* strokes;
};

constexpr Drawing kDrawings[] = {
    {u' ', 1.6f, ""},
    {u'A', 4.2f, "L 0 6 2.1 0 4.2 6 L 0.75 4 3.45 4"},
    {u'B', 3.9f, "L 2.2 3 0 3 0 0 2.2 0 A 2.2 1.5 1.5 1.5 -90 90 L 0 3 0 6 2.4 6 A 2.4 4.5 1.5 1.5 -90 90"},
    {u'C', 3.9f, "A 2.3 3 2.3 3 50 310"},
    {u'D', 4.2f, "L 1.4 0 0 0 0 6 1.4 6 A 1.4 3 2.8 3 -90 90"},
    {u'E', 3.3f, "L 3.3 0 0 0 0 6 3.3 6 L 0 3 2.8 3"},
    {u'F', 3.2f, "L 3.2 0 0 0 0 6 L 0 3 2.7 3"},
    {u'G', 4.5f, "A 2.3 3 2.3 3 12 310 L 4.5 6 4.5 3.3 2.7 3.3"},
    {u'H', 4, "L 0 0 0 6 L 4 0 4 6 L 0 3 4 3"},
    {u'I', 2, "L 0 0 2 0 L 1 0 1 6 L 0 6 2 6"},
    {u'J', 2.8f, "L 2.8 0 2.8 4.4 A 1.4 4.4 1.4 1.6 0 160"},
    {u'K', 3.9f, "L 0 0 0 6 L 3.7 0 0 3.7 L 1.4 2.4 3.9 6"},
    {u'L', 3.2f, "L 0 0 0 6 3.2 6"},
    {u'M', 5, "L 0 6 0 0 2.5 4 5 0 5 6"},
    {u'N', 4.1f, "L 0 6 0 0 4.1 6 4.1 0"},
    {u'O', 4.6f, "A 2.3 3 2.3 3 0 360"},
    {u'P', 3.8f, "L 0 6 0 0 2.1 0 A 2.1 1.7 1.7 1.7 -90 90 L 2.1 3.4 0 3.4"},
    {u'Q', 4.6f, "A 2.3 3 2.3 3 0 360 L 2.8 4.4 4.6 6.5"},
    {u'R', 3.9f, "L 0 6 0 0 2.1 0 A 2.1 1.7 1.7 1.7 -90 90 L 2.1 3.4 0 3.4 L 1.9 3.4 3.9 6"},
    {u'S', 3.7f, "A 1.9 1.5 1.7 1.5 -30 -270 A 1.9 4.5 1.8 1.5 -90 150"},
    {u'T', 4, "L 0 0 4 0 L 2 0 2 6"},
    {u'U', 4, "L 0 0 0 4 A 2 4 2 2 180 0 L 4 4 4 0"},
    {u'V', 4.2f, "L 0 0 2.1 6 4.2 0"},
    {u'W', 6, "L 0 0 1.5 6 3 1 4.5 6 6 0"},
    {u'X', 4, "L 0 0 4 6 L 4 0 0 6"},
    {u'Y', 4, "L 0 0 2 3.2 4 0 L 2 3.2 2 6"},
    {u'Z', 3.8f, "L 0 0 3.8 0 0 6 3.8 6"},
    {u'a', 3.3f, "A 1.65 4 1.65 2 0 360 L 3.3 2 3.3 6"},
    {u'b', 3.3f, "L 0 0 0 6 A 1.65 4 1.65 2 0 360"},
    {u'c', 3, "A 1.75 4 1.75 2 45 315"},
    {u'd', 3.3f, "L 3.3 0 3.3 6 A 1.65 4 1.65 2 0 360"},
    {u'e', 3.5f, "L 0 4 3.5 4 A 1.75 4 1.75 2 0 -315"},
    {u'f', 2.3f, "A 2 1.3 1.1 1.3 -70 -180 L 0.9 1.3 0.9 6 L 0 2 2.1 2"},
    {u'g', 3.3f, "A 1.65 4 1.65 2 0 360 L 3.3 2 3.3 6.4 A 1.65 6.4 1.65 1.6 0 150"},
    {u'h', 3.1f, "L 0 0 0 6 A 1.55 3.6 1.55 1.6 -180 0 L 3.1 3.6 3.1 6"},
    {u'i', 0.4f, "L 0.2 2 0.2 6 L 0.2 0.3 0.2 0.3"},
    {u'j', 1.3f, "L 1.1 2 1.1 6.7 A 0.1 6.7 1 1.3 0 95 L 1.1 0.3 1.1 0.3"},
    {u'k', 3.1f, "L 0 0 0 6 L 2.9 2 0 4.6 L 1.1 3.7 3.1 6"},
    {u'l', 1.1f, "L 0.1 0 0.1 4.9 A 1.1 4.9 1 1.1 180 90"},
    {u'm', 5, "L 0 2 0 6 A 1.25 3.4 1.25 1.4 -180 0 L 2.5 3.4 2.5 6 A 3.75 3.4 1.25 1.4 -180 0 L 5 3.4 5 6"},
    {u'n', 3.1f, "L 0 2 0 6 A 1.55 3.6 1.55 1.6 -180 0 L 3.1 3.6 3.1 6"},
    {u'o', 3.5f, "A 1.75 4 1.75 2 0 360"},
    {u'p', 3.3f, "L 0 2 0 8 A 1.65 4 1.65 2 0 360"},
    {u'q', 3.3f, "L 3.3 2 3.3 8 A 1.65 4 1.65 2 0 360"},
    {u'r', 2.2f, "L 0 2 0 6 A 1.5 3.7 1.5 1.7 -180 -65"},
    {u's', 2.9f, "A 1.5 3 1.3 1 -30 -270 A 1.5 5 1.4 1 -90 150"},
    {u't', 2.2f, "L 0.9 0.6 0.9 4.9 A 2 4.9 1.1 1.1 180 75 L 0 2 2.1 2"},
    {u'u', 3.1f, "L 0 2 0 4.4 A 1.55 4.4 1.55 1.6 180 0 L 3.1 2 3.1 6"},
    {u'v', 3.3f, "L 0 2 1.65 6 3.3 2"},
    {u'w', 4.8f, "L 0 2 1.2 6 2.4 2.6 3.6 6 4.8 2"},
    {u'x', 3.1f, "L 0 2 3.1 6 L 3.1 2 0 6"},
    {u'y', 3.3f, "L 0 2 1.7 6 L 3.3 2 0.9 8"},
    {u'z', 3, "L 0 2 3 2 0 6 3 6"},
    {u'0', 3.8f, "A 1.9 3 1.9 3 0 360 L 1.3 4 2.5 2"},
    {u'1', 2.8f, "L 0 1.3 1.4 0 1.4 6 L 0 6 2.8 6"},
    {u'2', 3.7f, "A 1.8 1.7 1.7 1.7 -170 30 L 3.27 2.55 0 6 3.7 6"},
    {u'3', 3.6f, "A 1.7 1.45 1.5 1.45 -150 90 A 1.7 4.45 1.9 1.55 -90 150"},
    {u'4', 4, "L 3 6 3 0 0 4.2 4 4.2"},
    {u'5', 3.6f, "L 3.3 0 0.4 0 0.24 2.88 A 1.7 4.1 1.9 1.9 -140 145"},
    {u'6', 3.8f, "A 1.9 4.1 1.9 1.9 0 360 A 3.1 4.1 3.1 4.1 -180 -100"},
    {u'7', 3.7f, "L 0 0 3.7 0 1.3 6"},
    {u'8', 3.8f, "A 1.9 1.4 1.5 1.4 0 360 A 1.9 4.4 1.9 1.6 0 360"},
    {u'9', 3.8f, "A 1.9 1.9 1.9 1.9 0 360 A 0.7 1.9 3.1 4.1 0 80"},
    {u'.', 0.4f, "L 0.2 5.9 0.2 5.9"},
    {u',', 0.8f, "L 0.6 5.8 0.6 6.1 0.1 7.2"},
    {u'!', 0.4f, "L 0.2 0 0.2 4 L 0.2 5.9 0.2 5.9"},
    {u'?', 3.2f, "A 1.6 1.6 1.6 1.6 -170 60 L 2.4 2.99 1.6 3.6 1.6 4.2 L 1.6 5.9 1.6 5.9"},
    {u'\'', 0.4f, "L 0.2 0 0.2 1.6"},
    {u'"', 1.6f, "L 0.2 0 0.2 1.6 L 1.4 0 1.4 1.6"},
    {u'-', 2.4f, "L 0 3.8 2.4 3.8"},
    {u'_', 4, "L 0 7 4 7"},
    {u':', 0.4f, "L 0.2 2.6 0.2 2.6 L 0.2 5.9 0.2 5.9"},
    {u';', 0.8f, "L 0.6 2.6 0.6 2.6 L 0.6 5.8 0.6 6.1 0.1 7.2"},
    {u'&', 4.4f,
     "L 4.4 6 1 2.1 A 1.9 1.3 1.1 1.3 145 390 L 2.85 1.95 0.8 3.4 A 1.8 4.6 1.8 1.4 -125 -315 L 3.07 5.59 4.2 3.6"},
    {u'+', 3.6f, "L 1.8 1.9 1.8 5.5 L 0 3.7 3.6 3.7"},
    {u'=', 3.4f, "L 0 2.8 3.4 2.8 L 0 4.6 3.4 4.6"},
    {u'*', 2.6f, "L 1.3 0 1.3 3 L 0 0.75 2.6 2.25 L 2.6 0.75 0 2.25"},
    {u'#', 4, "L 1.4 0.4 0.8 5.6 L 3.2 0.4 2.6 5.6 L 0.2 2.1 4 2.1 L 0 3.9 3.8 3.9"},
    {u'%', 4.6f, "A 1 1.4 1 1.3 0 360 A 3.6 4.6 1 1.3 0 360 L 4 0 0.6 6"},
    {u'@', 5.4f, "A 2.7 3.6 1.1 1.3 0 360 L 3.8 2.3 3.8 4.2 A 4.6 4.2 0.8 0.8 180 0 A 2.7 3.4 2.7 3 15 -290"},
    {u'(', 1.3f, "A 2.2 3 2.2 4 -115 -245"},
    {u')', 1.3f, "A -0.9 3 2.2 4 -65 65"},
    {u'/', 2.8f, "L 2.8 -0.5 0 6.8"},
    {u'\\', 2.8f, "L 0 -0.5 2.8 6.8"},
    {u'<', 3, "L 3 1.7 0 3.7 3 5.7"},
    {u'>', 3, "L 0 1.7 3 3.7 0 5.7"},
    {u'[', 1.3f, "L 1.3 -0.6 0 -0.6 0 6.8 1.3 6.8"},
    {u']', 1.3f, "L 0 -0.6 1.3 -0.6 1.3 6.8 0 6.8"},
    {u'{', 1.8f, "L 1.8 -0.6 1.3 -0.6 0.9 0 0.9 2.4 0 3.1 0.9 3.8 0.9 6.2 1.3 6.8 1.8 6.8"},
    {u'}', 1.8f, "L 0 -0.6 0.5 -0.6 0.9 0 0.9 2.4 1.8 3.1 0.9 3.8 0.9 6.2 0.5 6.8 0 6.8"},
    {u'|', 0.4f, "L 0.2 -0.6 0.2 6.8"},
    {u'~', 3.6f, "A 0.9 3.9 0.9 0.8 -180 -30 L 1.68 3.5 1.92 3.9 A 2.7 3.5 0.9 0.8 150 0"},
    {u'^', 2.6f, "L 0 1.7 1.3 0 2.6 1.7"},
    {u'`', 1, "L 0 0 1 1.2"},
    {u'$', 3.7f, "A 1.9 1.8 1.7 1.2 -30 -270 A 1.9 4.2 1.8 1.2 -90 150 L 1.9 -0.5 1.9 6.5"},
    {u'\u00A1', 0.4f, "L 0.2 3.6 0.2 7.6 L 0.2 1.9 0.2 1.9"},
    {u'\u00BF', 3.2f, "A 1.6 6 1.6 1.6 10 240 L 0.8 4.61 1.6 4 1.6 3.4 L 1.6 1.7 1.6 1.7"},
    {u'\u00AB', 3.2f, "L 1.4 2.4 0 4 1.4 5.6 L 3.2 2.4 1.8 4 3.2 5.6"},
    {u'\u00BB', 3.2f, "L 0 2.4 1.4 4 0 5.6 L 1.8 2.4 3.2 4 1.8 5.6"},
    {u'\u00C6', 5.8f, "L 5.8 0 2.7 0 0 6 L 2.9 0 2.9 6 5.8 6 L 1 4 2.9 4 L 2.9 3 5.4 3"},
    {u'\u00E6', 6, "A 1.6 4 1.6 2 0 360 L 3.1 2.4 3.1 5.4 L 3.1 4 6 4 A 4.55 4 1.45 2 0 -315"},
    {u'\u00D8', 4.6f, "A 2.3 3 2.3 3 0 360 L 0.3 6.4 4.3 -0.4"},
    {u'\u00F8', 3.5f, "A 1.75 4 1.75 2 0 360 L 0.1 6.4 3.4 1.6"},
    {u'\u0152', 6.2f, "A 2.3 3 2.3 3 -65 -295 L 3.3 0 3.3 6 L 6.2 0 3.3 0 L 6.2 6 3.3 6 L 3.3 3 5.8 3"},
    {u'\u0153', 6.4f, "A 1.7 4 1.7 2 0 360 L 3.4 4 6.4 4 A 4.9 4 1.5 2 0 -315"},
    {u'\u00DF', 3.5f, "L 0 6 0 1.7 A 1.5 1.7 1.5 1.7 -180 60 A 1.7 4.6 1.7 1.4 -75 130"},
    {u'\u0131', 0.4f, "L 0.2 2 0.2 6"}, // the i that takes an accent
};

// Letters with a mark: from U+00C0 on and again from U+00E0 on, the letter below and the mark. A dot has neither.
constexpr std::u16string_view kBelow = u"AAAAAA.CEEEEIIII.NOOOOO..UUUUY..";
constexpr std::string_view kMarks = "`'^~:o.,`'^:`'^:.~`'^~:..`'^:'..";

// Around the middle of the letter, which is at 0. The letter's top is at 0 too.
const char* GetMark(char mark) {
    switch (mark) {
    case '`':
        return "L -0.8 -2 0.3 -1";
    case '\'':
        return "L 0.8 -2 -0.3 -1";
    case '^':
        return "L -1.1 -1 0 -2 1.1 -1";
    case '~':
        return "L -1.3 -1.1 -0.6 -1.7 0.6 -1.1 1.3 -1.7";
    case ':':
        return "L -0.9 -1.5 -0.9 -1.5 L 0.9 -1.5 0.9 -1.5";
    case 'o':
        return "A 0 -1.6 0.7 0.7 0 360";
    default:
        return "L 0 6 0.1 6.7 A -0.1 7.3 0.7 0.6 -75 130"; // below the line
    }
}

struct Point {
    float x;
    float y;
};
using Line = std::vector<Point>;

struct Letter {
    float width = 0;
    std::vector<Line> lines;
};

void Add(Letter& letter, const char* strokes, float x, float y) {
    const auto readNumber = [&] {
        char* end = nullptr;
        const float number = std::strtof(strokes, &end);
        strokes = end;
        return number;
    };
    while (*strokes) {
        Line line;
        if (*strokes++ == 'L') {
            while (*strokes && *(strokes + 1) != 'L' && *(strokes + 1) != 'A') {
                const float column = readNumber();
                line.push_back({column + x, readNumber() + y});
            }
        } else {
            const float centerX = readNumber() + x;
            const float centerY = readNumber() + y;
            const float width = readNumber();
            const float height = readNumber();
            const float from = readNumber();
            const float to = readNumber();
            const int count = static_cast<int>(std::fabs(to - from) / 10) + 1;
            for (int i = 0; i <= count; i++) {
                const float angle = (from + (to - from) * static_cast<float>(i) / static_cast<float>(count)) *
                                    std::numbers::pi_v<float> / 180;
                line.push_back({centerX + width * std::cos(angle), centerY + height * std::sin(angle)});
            }
        }
        letter.lines.push_back(line);
        strokes += *strokes == ' ';
    }
}

using Letters = std::map<char16_t, Letter>;

Letters MakeLetters() {
    Letters letters;
    for (const Drawing& drawing : kDrawings) {
        Letter& letter = letters[drawing.character];
        letter.width = drawing.width;
        Add(letter, drawing.strokes, 0, 0);
    }
    for (std::size_t i = 0; i < 2 * kBelow.size(); i++) {
        const std::size_t place = i % kBelow.size();
        const bool isSmall = i >= kBelow.size();
        if (kMarks[place] == '.') {
            continue;
        }
        const char16_t below = static_cast<char16_t>(kBelow[place] + (isSmall ? u'a' - u'A' : 0));
        Letter letter = letters.at(below == u'i' ? u'\u0131' : below);
        const float top = isSmall && kMarks[place] != ',' ? 2.0f : 0.0f;
        Add(letter, GetMark(kMarks[place]), letter.width / 2, top);
        letters[static_cast<char16_t>(0xC0 + i)] = letter;
    }
    Letter& last = letters[u'\u00FF'] = letters.at(u'y');
    Add(last, GetMark(':'), last.width / 2, 2);
    letters.erase(u'\u0131');
    return letters;
}

const Letters& GetLetters() {
    static const Letters& letters = *new Letters(MakeLetters());
    return letters;
}

const Letter& GetLetter(char16_t character) {
    static const Letter& box = *new Letter{3, {{{0, 0}, {3, 0}, {3, 6}, {0, 6}, {0, 0}}}};
    const auto found = GetLetters().find(character);
    return found == GetLetters().end() ? box : found->second;
}

constexpr float kCapital = 6; // the units of its height
constexpr float kPen = 0.36f; // half its width
constexpr float kDot = 1.5f;  // how much larger a dot is than the pen
constexpr float kGap = 1.5f;  // between letters, from the middle of one stroke to the next

void Mix(Image& image, int x, int y, Color color, float amount) {
    unsigned char* pixel = &image.pixels[(static_cast<std::size_t>(y) * image.width + x) * 4];
    const unsigned char parts[3] = {color.red, color.green, color.blue};
    for (int i = 0; i < 3; i++) {
        pixel[i] = static_cast<unsigned char>(
            std::lround(static_cast<float>(pixel[i]) + (static_cast<float>(parts[i]) - pixel[i]) * amount));
    }
    pixel[3] = 255;
}

float GetDistance(Point point, Point from, Point to) {
    const Point way{to.x - from.x, to.y - from.y};
    const float squared = way.x * way.x + way.y * way.y;
    const float along = squared == 0 ? 0
                                     : std::clamp(((point.x - from.x) * way.x + (point.y - from.y) * way.y) / squared,
                                                  0.0f, 1.0f);
    return std::hypot(point.x - from.x - way.x * along, point.y - from.y - way.y * along);
}

// The pixels of a picture that are at most `reach` from a part of it
struct Range {
    int left, top, right, bottom;
};
Range GetRange(const Image& image, Point low, Point high, float reach) {
    return {std::max(0, static_cast<int>(std::floor(low.x - reach))),
            std::max(0, static_cast<int>(std::floor(low.y - reach))),
            std::min(image.width, static_cast<int>(std::ceil(high.x + reach))),
            std::min(image.height, static_cast<int>(std::ceil(high.y + reach)))};
}

} // namespace

bool HasLetter(char16_t character) {
    return GetLetters().contains(character);
}

float GetTextWidth(std::u16string_view text, float size) {
    float width = text.empty() ? 0 : -kGap;
    for (const char16_t character : text) {
        width += GetLetter(character).width + kGap;
    }
    return width * size / kCapital;
}

void DrawText(Image& image, float x, float y, float size, std::u16string_view text, Color color) {
    const float unit = size / kCapital;
    const float pen = std::max(kPen * unit, 0.5f);
    std::vector<float> covered; // how much of each pixel the letter covers, so that crossing strokes count once
    for (const char16_t character : text) {
        const Letter& letter = GetLetter(character);
        const Range all =
            GetRange(image, {x - 2 * unit, y - 9 * unit}, {x + (letter.width + 2) * unit, y + 3 * unit}, 1);
        const int width = std::max(0, all.right - all.left);
        covered.assign(static_cast<std::size_t>(width) * std::max(0, all.bottom - all.top), 0);
        for (const Line& line : letter.lines) {
            for (std::size_t i = 1; i < line.size() && !covered.empty(); i++) {
                const Point from{x + line[i - 1].x * unit, y + (line[i - 1].y - kCapital) * unit};
                const Point to{x + line[i].x * unit, y + (line[i].y - kCapital) * unit};
                const bool isDot = from.x == to.x && from.y == to.y;
                const float reach = isDot ? pen * kDot : pen;
                const Range range = GetRange(image, {std::min(from.x, to.x), std::min(from.y, to.y)},
                                             {std::max(from.x, to.x), std::max(from.y, to.y)}, reach + 1);
                for (int row = std::max(range.top, all.top); row < std::min(range.bottom, all.bottom); row++) {
                    for (int column = std::max(range.left, all.left); column < std::min(range.right, all.right);
                         column++) {
                        const Point middle{static_cast<float>(column) + 0.5f, static_cast<float>(row) + 0.5f};
                        float& amount = covered[static_cast<std::size_t>(row - all.top) * width + column - all.left];
                        amount = std::max(amount, std::clamp(reach + 0.5f - GetDistance(middle, from, to), 0.0f, 1.0f));
                    }
                }
            }
        }
        for (std::size_t i = 0; i < covered.size(); i++) {
            if (covered[i] > 0) {
                Mix(image, all.left + static_cast<int>(i % width), all.top + static_cast<int>(i / width), color,
                    covered[i]);
            }
        }
        x += (letter.width + kGap) * unit;
    }
}

void DrawBox(Image& image, float x, float y, float width, float height, float radius, Color color) {
    const Range range = GetRange(image, {x, y}, {x + width, y + height}, 1);
    for (int row = range.top; row < range.bottom; row++) {
        for (int column = range.left; column < range.right; column++) {
            const Point middle{static_cast<float>(column) + 0.5f, static_cast<float>(row) + 0.5f};
            const Point inner{std::clamp(middle.x, x + radius, x + width - radius),
                              std::clamp(middle.y, y + radius, y + height - radius)};
            const float distance = std::hypot(middle.x - inner.x, middle.y - inner.y);
            const float amount = distance == 0 ? 1 : std::clamp(radius + 0.5f - distance, 0.0f, 1.0f);
            if (amount > 0) {
                Mix(image, column, row, color, amount);
            }
        }
    }
}

} // namespace Imamura::Keyboard
