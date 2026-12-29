// Copies memory and pictures as the chip does, and shows the ones that are for a screen.
#include <algorithm>
#include <cstring>
#include <iterator>
#include <vector>

#include <SDL3/SDL.h>

#include "drawing.h"
#include "graphics/copies.h"
#include "graphics/screens.h"
#include "imamura/memory.h"
#include "imamura/texture.h"
#include "imamura/video.h"
#include "video/window.h"

using namespace Imamura::Graphics;

static constexpr unsigned kVideo = kVideoMemory;
static constexpr unsigned kMain = kMainMemory;

static unsigned char* At(unsigned address, unsigned size = 1) {
    void* memory = GetGraphicsMemory(address, size);
    CHECK(memory);
    return static_cast<unsigned char*>(memory);
}

static void Copies() {
    for (unsigned i = 0; i < 256; i++) {
        *At(kMain + i) = static_cast<unsigned char>(i);
    }
    CHECK(CopyGraphicsMemory(kMain + 3, kVideo + 5, 100));
    CHECK(std::memcmp(At(kMain + 3), At(kVideo + 5), 100) == 0 && *At(kVideo + 105) == 0 && *At(kVideo + 4) == 0);
    // One that is not in the memory is left out.
    CHECK(!CopyMemory(kMain, kVideo + kVideoMemorySize - 4, 8) && *At(kVideo + kVideoMemorySize - 4) == 0);
    CHECK(!CopyMemory(0x1000, kVideo, 8));

    // Three rows of 32 bytes with 16 after each. What is between them stays as it was.
    constexpr unsigned kRows = kVideo + 0x1000;
    std::memset(At(kRows, 3 * 48), 0xEE, 3 * 48);
    CHECK(CopyPictureRows(kMain, kRows, 32, 16, 3 * 32));
    for (unsigned i = 0; i < 3 * 48; i++) {
        CHECK(*At(kRows + i) == (i % 48 < 32 ? i : 0xEE));
    }
    // The gap after the last row does not have to be in the memory.
    constexpr unsigned kEnd = kVideo + kVideoMemorySize;
    CHECK(CopyRows({kMain, kEnd - 80, 32, 16, 64}) && *At(kEnd - 1) == 79);
    // These are left out: not all there, no width, gap or size, half a row, half a step, and onto itself.
    CHECK(!CopyRows({kMain + 16, kEnd - 64, 32, 16, 64}) && !CopyRows({0x1000, kRows, 32, 16, 64}));
    CHECK(!CopyRows({kMain, kRows, 0, 16, 64}) && !CopyRows({kMain, kRows, 32, 0, 64}));
    CHECK(!CopyRows({kMain, kRows, 32, 16, 0}) && !CopyRows({kMain, kRows, 32, 16, 48}));
    CHECK(!CopyRows({kMain, kRows, 24, 16, 48}) && !CopyRows({kMain, kRows, 32, 8, 64}));
    CHECK(!CopyRows({kMain, kMain + 64, 32, 16, 64}) && !CopyRows({kMain + 64, kMain, 32, 16, 64}));
    CHECK(*At(kRows) == 0 && *At(kEnd - 1) == 79 && *At(kMain + 64) == 64);
    CHECK(CopyRows({kMain, kMain + 80, 32, 16, 64}) && *At(kMain + 80) == 0); // right behind itself
}

// Where the pixel of a picture in tiles is, written out for its first tiles.
static unsigned FindTiled(unsigned x, unsigned y, unsigned width) {
    unsigned place = y / 8 * width / 8 + x / 8;
    for (unsigned bit = 4; bit != 0; bit /= 2) {
        place = place * 4 + (y & bit ? 2 : 0) + (x & bit ? 1 : 0);
    }
    return place;
}

static constexpr unsigned kFrom = kMain + 0x1000;
static constexpr unsigned kTo = kVideo + 0x1000;

// The colour the tests give to a pixel, with red in the highest byte
static unsigned MakeColor(unsigned x, unsigned y) {
    return (x * 8) << 24 | (y * 8) << 16 | (x + y) << 8 | 0xFF;
}

static void SetWord(unsigned address, unsigned value) {
    std::memcpy(At(address, 4), &value, 4);
}

static unsigned GetValue(unsigned address, unsigned size) {
    unsigned value = 0;
    std::memcpy(&value, At(address, size), size);
    return value;
}

static void MakeSource(bool isTiled) {
    for (unsigned y = 0; y < 16; y++) {
        for (unsigned x = 0; x < 24; x++) {
            SetWord(kFrom + (isTiled ? FindTiled(x, y, 24) : y * 24 + x) * 4, MakeColor(x, y));
        }
    }
}

struct Size {
    unsigned width;
    unsigned height;
};

struct Options {
    unsigned fromForm = 0; // RGBA8
    unsigned toForm = 0;
    bool isFromTiled = true;
    bool isToTiled = false;
    bool isFlipped = false;
    unsigned scaling = kNotScaled;
};

static bool Move(unsigned from, Size fromSize, unsigned to, Size toSize, const Options& options = {}) {
    return TransferMemory({from, to, fromSize.width, fromSize.height, toSize.width, toSize.height, options.fromForm,
                           options.toForm, options.isFromTiled, options.isToTiled, options.isFlipped,
                           options.scaling});
}

static void Transfers() {
    MakeSource(true);
    constexpr Size kWhole = {24, 16};
    const auto each = [](unsigned width, unsigned height, auto&& check) {
        for (unsigned y = 0; y < height; y++) {
            for (unsigned x = 0; x < width; x++) {
                CHECK(check(x, y));
            }
        }
    };
    // Tiles to rows, as they go to a screen
    CHECK(Move(kFrom, kWhole, kTo, kWhole));
    each(24, 16, [](unsigned x, unsigned y) { return GetValue(kTo + (y * 24 + x) * 4, 4) == MakeColor(x, y); });
    // The other forms, and only a part of it
    CHECK(Move(kFrom, kWhole, kTo, {20, 9}, {.toForm = 1}));
    each(20, 9, [](unsigned x, unsigned y) { return GetValue(kTo + (y * 20 + x) * 3, 3) == MakeColor(x, y) >> 8; });
    const auto getSmall = [](unsigned index) { return GetValue(kTo + index * 2, 2); };
    CHECK(Move(kFrom, kWhole, kTo, kWhole, {.toForm = 2}));
    CHECK(getSmall(15 * 24 + 23) == (23u << 11 | (120u >> 2) << 5 | 38u >> 3));
    CHECK(Move(kFrom, kWhole, kTo, kWhole, {.toForm = 3}));
    CHECK(getSmall(15 * 24 + 23) == (23u << 11 | 15u << 6 | (38u >> 3) << 1 | 1));
    CHECK(Move(kFrom, kWhole, kTo, kWhole, {.toForm = 4}));
    CHECK(getSmall(15 * 24 + 23) == (11u << 12 | 7u << 8 | 2u << 4 | 15));
    // And back from one of them: 4 bits become 8.
    CHECK(Move(kTo, kWhole, kTo + 0x1000, kWhole, {.fromForm = 4, .isFromTiled = false}));
    CHECK(GetValue(kTo + 0x1000 + (15 * 24 + 23) * 4, 4) == 0xBB7722FF);
    // Upside down
    CHECK(Move(kFrom, kWhole, kTo, kWhole, {.isFlipped = true}));
    each(24, 16, [](unsigned x, unsigned y) { return GetValue(kTo + (y * 24 + x) * 4, 4) == MakeColor(x, 15 - y); });
    // Half as wide, then half as high too
    CHECK(Move(kFrom, kWhole, kTo, kWhole, {.scaling = kHalfWidth}));
    each(12, 16, [](unsigned x, unsigned y) {
        return GetValue(kTo + (y * 12 + x) * 4, 4) == ((x * 16 + 4) << 24 | y * 8 << 16 | (2 * x + y) << 8 | 0xFF);
    });
    CHECK(Move(kFrom, kWhole, kTo, {16, 16}, {.isToTiled = true, .scaling = kHalfSize}));
    each(8, 8, [](unsigned x, unsigned y) {
        return GetValue(kTo + FindTiled(x, y, 8) * 4, 4) ==
               ((x * 16 + 4) << 24 | (y * 16 + 4) << 16 | (2 * x + 2 * y + 1) << 8 | 0xFF);
    });
    // Tiles to tiles, and rows to tiles
    CHECK(Move(kFrom, kWhole, kTo, kWhole, {.isToTiled = true}));
    each(24, 16, [](unsigned x, unsigned y) { return GetValue(kTo + FindTiled(x, y, 24) * 4, 4) == MakeColor(x, y); });
    MakeSource(false);
    constexpr Options kToTiles = {.isFromTiled = false, .isToTiled = true};
    CHECK(Move(kFrom, kWhole, kTo, {16, 8}, kToTiles));
    each(16, 8, [](unsigned x, unsigned y) { return GetValue(kTo + FindTiled(x, y, 16) * 4, 4) == MakeColor(x, y); });

    // These are left out.
    SetWord(kTo, 0x12345678);
    SetWord(kVideo + kVideoMemorySize - 4, 0x12345678);
    CHECK(!Move(kFrom, kWhole, kTo, kWhole, {.fromForm = 5}));
    CHECK(!Move(kFrom, kWhole, kTo, kWhole, {.toForm = 5}));
    CHECK(!Move(kFrom, kWhole, kTo, kWhole, {.scaling = 3}));
    CHECK(!Move(kFrom, kWhole, kTo, {25, 16}) && !Move(kFrom, kWhole, kTo, {24, 17}));
    CHECK(!Move(kFrom, kWhole, kTo, {24, 0}) && !Move(kFrom, kWhole, kTo, {0, 16}));
    CHECK(!Move(kFrom, {20, 16}, kTo, {16, 16}) && !Move(kFrom, {24, 12}, kTo, {16, 8}));
    CHECK(!Move(kFrom, kWhole, kTo, {12, 8}, kToTiles) && !Move(kFrom, kWhole, kTo, {16, 12}, kToTiles));
    CHECK(!Move(kFrom, kWhole, kTo, {16, 16}, {.isFromTiled = false, .isToTiled = true, .scaling = kHalfWidth}));
    CHECK(!Move(0x1000, kWhole, kTo, kWhole) && !Move(kFrom, kWhole, 0x1000, kWhole));
    CHECK(!Move(kFrom, kWhole, kVideo + kVideoMemorySize - 24 * 16 * 4 + 4, kWhole));
    CHECK(GetValue(kTo, 4) == 0x12345678 && GetValue(kVideo + kVideoMemorySize - 4, 4) == 0x12345678);
}

struct Rgb {
    int red;
    int green;
    int blue;
};

static Rgb GetWindowPixel(int x, int y) {
    SDL_Surface* surface = Video::ReadWindow();
    CHECK(surface);
    Uint8 red, green, blue;
    CHECK(SDL_ReadSurfacePixel(surface, x, y, &red, &green, &blue, nullptr));
    SDL_DestroySurface(surface);
    return {red, green, blue};
}

static bool IsSame(const Rgb& a, const Rgb& b) {
    return a.red == b.red && a.green == b.green && a.blue == b.blue;
}

static void OpenTestWindow() {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    CHECK(OpenWindow("test") && SDL_SetWindowSize(Video::GetWindow(), kTopWidth, kTopHeight + kTouchHeight));
    CHECK(UpdateWindow());
}

// A whole frame without a graphics card: both screens are cleared, turned into what a screen takes, and shown.
static void Frame() {
    OpenTestWindow();
    constexpr unsigned kTop = kVideo;
    constexpr unsigned kTouch = kVideo + 480 * 400 * 4;
    constexpr unsigned kTopScreen = kMain + 0x100000;
    constexpr unsigned kTouchScreen = kMain + 0x200000;
    CHECK(FillGraphicsMemory(kTop, kTop + 480 * 400 * 4, 0x102030FF, 4));
    CHECK(FillGraphicsMemory(kTouch, kTouch + 240 * 320 * 4, 0x405060FF, 4));
    // Another colour in the first tile, which is at the bottom left
    CHECK(FillGraphicsMemory(kTop, kTop + 256, 0x708090FF, 4));
    CHECK(Move(kTop, {480, 400}, kTopScreen, {480, 400}, {.toForm = 1, .scaling = kHalfWidth}));
    CHECK(Move(kTouch, {240, 320}, kTouchScreen, {240, 320}, {.toForm = 1}));
    CHECK(ShowPicture({kTopScreen, 720, 1}, false) && ShowPicture({kTouchScreen, 720, 1}, true));
    CHECK(IsSame(GetWindowPixel(200, 100), {0x10, 0x20, 0x30}));
    CHECK(IsSame(GetWindowPixel(7, 236), {0x70, 0x80, 0x90}) && IsSame(GetWindowPixel(8, 236), {0x10, 0x20, 0x30}));
    CHECK(IsSame(GetWindowPixel(7, 235), {0x10, 0x20, 0x30}));
    CHECK(IsSame(GetWindowPixel(200, 300), {0x40, 0x50, 0x60}));
}

// Pictures the program wrote itself
static void Screens() {
    OpenTestWindow();
    // Three bytes a pixel, with more room in each row. The first pixel is the bottom left one.
    constexpr unsigned kTop = kMain + 0x1000;
    constexpr unsigned kRowSize = 240 * 3 + 48;
    unsigned char* memory = At(kTop, 400 * kRowSize);
    const auto set = [&](int x, int y, const Rgb& color) {
        unsigned char* pixel = memory + x * kRowSize + (239 - y) * 3;
        pixel[0] = static_cast<unsigned char>(color.blue);
        pixel[1] = static_cast<unsigned char>(color.green);
        pixel[2] = static_cast<unsigned char>(color.red);
    };
    set(0, 239, {1, 2, 3});
    set(399, 0, {4, 5, 6});
    set(10, 20, {7, 8, 9});
    CHECK(ShowPicture({kTop, kRowSize, 1}, false));
    CHECK(IsSame(GetWindowPixel(0, 239), {1, 2, 3}) && IsSame(GetWindowPixel(399, 0), {4, 5, 6}));
    CHECK(IsSame(GetWindowPixel(10, 20), {7, 8, 9}));
    // What the program writes later is not shown before it says so.
    set(10, 20, {70, 80, 90});
    CHECK(IsSame(GetWindowPixel(10, 20), {7, 8, 9}));

    // The other screen, and all the other forms
    constexpr unsigned kTouch = kVideo + 0x400;
    const unsigned char bytes[] = {0xFF, 30, 20, 10};
    std::memcpy(At(kTouch, 320 * 240 * 4) + 239 * 4, bytes, 4);
    CHECK(ShowPicture({kTouch, 240 * 4, 0}, true));
    CHECK(IsSame(GetWindowPixel(40, 240), {10, 20, 30}) && IsSame(GetWindowPixel(10, 20), {7, 8, 9}));
    const struct {
        unsigned form;
        unsigned short value;
        Rgb color;
    } kSmall[] = {{2, 0x8410, {132, 130, 132}}, {3, 0x8421, {132, 132, 132}}, {4, 0x1230, {17, 34, 51}}};
    for (const auto& [form, value, color] : kSmall) {
        std::memcpy(At(kTouch, 480) + 239 * 2, &value, 2);
        CHECK(ShowPicture({kTouch, 480, form}, true) && IsSame(GetWindowPixel(40, 240), color));
    }

    // Bad ones are left out, and the last picture stays. The last row may end where the memory does.
    constexpr unsigned kLast = kVideo + kVideoMemorySize - 320 * 480;
    CHECK(!ShowPicture({0, 480, 2}, true) && !ShowPicture({kTouch, 480, 5}, true));
    CHECK(!ShowPicture({kTouch, 0xFFFFFFFF, 2}, true) && !ShowPicture({kLast + 1, 480, 2}, true));
    CHECK(IsSame(GetWindowPixel(40, 240), {17, 34, 51}));
    CHECK(ShowPicture({kLast, 480, 2}, true) && IsSame(GetWindowPixel(40, 240), {0, 0, 0}));
}

// Lists that draw. The picture is 16 by 16, and its left half is red.
static constexpr Pixel kRed = {255, 0, 0, 255};

static bool Run(const std::function<void(CommandWriter&)>& add) {
    CommandWriter writer(kList, 0x40000);
    SetDefaults(writer);
    LoadPlainProgram(writer);
    add(writer);
    const unsigned size = writer.Finish();
    CHECK(size != 0);
    return RunCommandList(kList, size);
}

// Or less than the left half, up to another place from -1 to 1
static void AddLeft(CommandWriter& writer, float end) {
    std::vector<Vertex> vertices = Cover(kRed);
    std::vector<Vertex> second = vertices;
    // Two triangles
    const float corners[6][2] = {{-1, -1}, {end, -1}, {end, 1}, {-1, -1}, {end, 1}, {-1, 1}};
    vertices.insert(vertices.end(), second.begin(), second.end());
    for (int i = 0; i < 6; i++) {
        std::copy_n(corners[i], 2, vertices[i].position);
    }
    AddDraw(writer, vertices);
}

static void AddLeftHalf(CommandWriter& writer) {
    AddLeft(writer, 0);
}

static unsigned Expect(unsigned x) {
    return x < 8 ? 0xFF0000FF : kFillColor;
}

static void Drawn() {
    OpenDevice();
    const unsigned size = kSize * kSize * 4;
    constexpr Size kWhole = {kSize, kSize};
    const auto draw = [&] {
        CHECK(FillGraphicsMemory(kColor, kColor + size, kFillColor, 4));
        CHECK(FillGraphicsMemory(kDepth, kDepth + size, 0xFFFFFF, 4));
        CHECK(Run(AddLeftHalf));
    };
    const auto check = [](unsigned address, unsigned rowWidth, bool isTiled) {
        for (unsigned y = 0; y < kSize; y++) {
            for (unsigned x = 0; x < kSize; x++) {
                const unsigned place = isTiled ? FindTiled(x, y, rowWidth) : y * rowWidth + x;
                CHECK(GetValue(address + place * 4, 4) == Expect(x));
            }
        }
    };
    // What was drawn is in none of the memory until a copy needs it there.
    draw();
    CHECK(GetValue(kColor, 4) == kFillColor);
    CHECK(Move(kColor, kWhole, kMain + 0x100000, kWhole));
    check(kMain + 0x100000, kSize, false);
    draw();
    CHECK(CopyMemory(kColor, kMain + 0x110000, size));
    check(kMain + 0x110000, kSize, true);
    draw();
    // Half a tile of the two that a row has: no picture, so it goes to the memory.
    CHECK(CopyRows({kColor, kMain + 0x130000, 128, 384, 256}));
    CHECK(GetValue(kMain + 0x130000, 4) == Expect(0) && GetValue(kMain + 0x130000 + 512, 4) == Expect(0));
    CHECK(GetValue(kMain + 0x130000 + 128, 4) == 0);
    draw();
    CHECK(Move(kColor, kWhole, kMain + 0x140000, kWhole, {.isToTiled = true, .isFlipped = true}));
    check(kMain + 0x140000, kSize, true);
    draw();
    CHECK(Move(kColor, kWhole, kMain + 0x150000, kWhole, {.isToTiled = true, .scaling = kHalfWidth}));
    for (unsigned x = 0; x < 8; x++) {
        CHECK(GetValue(kMain + 0x150000 + FindTiled(x, 9, 8) * 4, 4) == Expect(2 * x));
    }

    // Copies as textures stay on the card, and a draw shows them.
    constexpr unsigned kTexture = kVideo + 0x20000;
    constexpr Options kTiles = {.isToTiled = true};
    const auto show = [&](unsigned address, int width, int height) {
        return Run([=](CommandWriter& writer) {
            writer.Write(kTexturesOn, 1);
            const unsigned values[] = {0, static_cast<unsigned>(width) << 16 | static_cast<unsigned>(height), 0, 0,
                                       address / 8};
            writer.WriteFollowing(kTexture0, values, 5);
            writer.Write(kTexture0Format, kRgba8);
            SetStage(writer, kStage0, 0x00030003);
            AddDraw(writer, Cover());
        }) && GetMissingFeature(0) == nullptr;
    };
    const auto has = [&](int x, int y, Pixel expected) {
        unsigned char pixels[kSize * kSize * 4];
        CHECK(TransferPicture(kColor, kSize, kSize, false, pixels));
        const unsigned char* pixel = &pixels[((kSize - 1 - x) * kSize + y) * 4];
        return pixel[0] == expected.red && pixel[1] == expected.green && pixel[2] == expected.blue;
    };
    draw();
    CHECK(Move(kColor, kWhole, kTexture, kWhole, kTiles) && GetValue(kTexture, 4) == 0);
    CHECK(show(kTexture, kSize, kSize) && has(7, 3, kRed) && has(8, 3, kBackground));
    draw();
    CHECK(Move(kColor, kWhole, kTexture + 0x1000, kWhole, {.isToTiled = true, .scaling = kHalfSize}));
    CHECK(GetValue(kTexture + 0x1000, 4) == 0);
    CHECK(show(kTexture + 0x1000, 8, 8) && has(7, 3, kRed) && has(8, 3, kBackground));
    // As the game does: the first 16 pixels of a picture that is 32 wide, into the last rows of a texture of 32 by 32.
    // Those are its lower part in memory and its upper one drawn.
    constexpr unsigned kLarge = kTexture + 0x2000;
    CHECK(FillGraphicsMemory(kLarge, kLarge + 0x1000, 0x010203FF, 4));
    CHECK(FillGraphicsMemory(kColor, kColor + 2 * size, kFillColor, 4));
    CHECK(FillGraphicsMemory(kDepth, kDepth + 2 * size, 0xFFFFFF, 4));
    CHECK(Run([](CommandWriter& writer) {
        SetPicture(writer, 2 * kSize, kSize);
        AddLeft(writer, -0.5f); // 8 of 32
    }));
    CHECK(CopyRows({kColor, kLarge + 32 * 16 * 4, 512, 512, size}));
    CHECK(GetValue(kLarge + 32 * 16 * 4, 4) == 0x010203FF);
    CHECK(show(kLarge, 32, 32));
    // Each pixel stands for two of the texture.
    CHECK(has(3, 12, kRed) || has(3, 3, kRed));
    CHECK(has(5, 12, kBackground) || has(5, 3, kBackground));
    CHECK(has(12, 12, {1, 2, 3, 255}) && has(12, 3, {1, 2, 3, 255}));
    // Memory that has changed since is newer than what was drawn.
    draw();
    SetWord(kColor, 0xAABBCCFF);
    FlushGraphicsMemory(kColor, 4);
    CHECK(Move(kColor, kWhole, kTexture, kWhole, kTiles) && GetValue(kTexture, 4) == 0xAABBCCFF);

    // Each way to change a texture's memory changes the texture, and each leaves what was drawn beside it.
    constexpr unsigned kSource = kMain + 0x160000;
    CHECK(FillGraphicsMemory(kSource, kSource + 0x400, 0x0000FFFF, 4));
    const std::function<bool()> changes[] = {
        [] { return CopyMemory(kSource, kTexture, 256); },
        [] { return CopyRows({kSource, kTexture, 256, 256, 256}); },
        [] { return Move(kSource, {8, 8}, kTexture, {8, 8}, {.isFromTiled = false, .isToTiled = true}); }};
    for (const auto& change : changes) {
        CHECK(FillGraphicsMemory(kTexture, kTexture + size, 0x00FF00FF, 4));
        CHECK(show(kTexture, kSize, kSize) && has(3, 12, {0, 255, 0, 255}) && has(3, 3, {0, 255, 0, 255}));
        CHECK(change());
        CHECK(show(kTexture, kSize, kSize) && (has(3, 12, {0, 0, 255, 255}) || has(3, 3, {0, 0, 255, 255})));
        draw();
        CHECK(Move(kColor, kWhole, kTexture, kWhole, kTiles) && change());
        CHECK(GetValue(kTexture, 4) == 0x0000FFFF && GetValue(kTexture + 256 + 4, 4) == Expect(9));
        CHECK(show(kTexture, kSize, kSize) && has(12, 3, kBackground) && has(12, 12, kBackground));
    }
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"memory", Copies}, {"transfers", Transfers}, {"frame", Frame}, {"screens", Screens}, {"drawn", Drawn}};
    return RunCase(cases, argc, argv);
}
