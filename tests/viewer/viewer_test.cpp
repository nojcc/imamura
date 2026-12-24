// Drives the viewer with simulated keys, in a window of SDL's dummy video driver, and compares what the window shows.
#include "viewer/viewer.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "../assets/texture_builder.h"
#include "assets/archive.h"
#include "assets/version.h"
#include "imamura/video.h"
#include "test.h"

using namespace Imamura;
namespace fs = std::filesystem;

typedef std::array<int, 3> Color;

constexpr Color kBackground{22, 24, 32};

static MadeTexture Plain(const std::string& name, int grey) {
    return {name, 0x6757, 0x1401, 8, 8, 1, std::string(64, static_cast<char>(grey))};
}

// 32 bits a pixel, by a function that gives red, green, blue and alpha.
template <typename Function> static std::string Paint(int width, int height, Function getPixel) {
    std::string data;
    for (int i = 0; i < width * height; i++) {
        int x = i / 64 % (width / 8) * 8;
        int y = i / 64 / (width / 8) * 8;
        for (int bit = 0; bit < 3; bit++) {
            x += (i >> (2 * bit) & 1) << bit;
            y += (i >> (2 * bit + 1) & 1) << bit;
        }
        const std::array<int, 4> pixel = getPixel(x, y);
        for (int channel = 3; channel >= 0; channel--) {
            data.push_back(static_cast<char>(pixel[channel]));
        }
    }
    return data;
}

// The large texture: every pixel tells where it is, and which level it belongs to.
constexpr int kBigWidth = 512;
constexpr int kBigHeight = 256;

static Color GetBigPixel(int level, int x, int y) {
    return {x & 0xFF, y, (x >> 8) + 0x40 * (level + 1)};
}

static std::string PaintBig(int level) {
    return Paint(kBigWidth >> level, kBigHeight >> level, [&](int x, int y) {
        const Color color = GetBigPixel(level, x, y);
        return std::array<int, 4>{color[0], color[1], color[2], 255};
    });
}

// The one with alpha
constexpr int kClearWidth = 16;
constexpr int kClearHeight = 8;

static std::array<int, 4> GetClearPixel(int x, int y) {
    return {200, 30 * y, 10, 17 * x};
}

// The greys of the plain textures, by their number in the collection. The large one is number 2.
constexpr int kBig = 2;
constexpr int kMany = 3;
constexpr int kManyCount = 130;
constexpr int kClear = kMany + kManyCount;

static int GetGrey(int index) {
    return index < kBig ? 10 * (index + 1) : 30 + index - kMany;
}

static void WriteFile(const fs::path& path, const std::string& data) {
    fs::create_directories(path.parent_path());
    CHECK(std::ofstream(path, std::ios::binary) << data);
}

// Each case has a folder of its own, because they run at the same time.
static fs::path MakeFolder(const std::string& name) {
    const fs::path folder = "made_up_textures_" + name;
    fs::remove_all(folder);

    Assets::Archive archive;
    archive.types = {{"cmb", {0}}};
    archive.files = {{"m", "m.cmb", MakeModel({Plain("skin", GetGrey(0)), Plain("eye", GetGrey(1))})}};
    std::vector<MadeTexture> many;
    for (int i = 0; i < kManyCount; i++) {
        many.push_back(Plain("t" + std::to_string(i), GetGrey(kMany + i)));
    }
    const std::string big = PaintBig(0) + PaintBig(1);
    const std::string clear = Paint(kClearWidth, kClearHeight, GetClearPixel);
    const std::pair<const char*, std::string> files[] = {
        {"actors/a.gar", Assets::WriteArchive(archive)},
        {"actors/broken.ctxb", MakeTextureFile(Plain("x", 1)).substr(0, 0x70)},
        {"big.ctxb", MakeTextureFile({"big", 0x6752, 0x1401, kBigWidth, kBigHeight, 2, big})},
        {"many.cmb", MakeModel(many)},
        {"misc/other.txt", "no texture"},
        {"z/clear.ctxb", MakeTextureFile({"", 0x6752, 0x1401, kClearWidth, kClearHeight, 1, clear})},
    };
    std::string manifest = std::string("imamura-game 2\n") + Assets::kUsa11.id + "\n";
    for (const auto& [path, data] : files) {
        WriteFile(folder / "romfs" / path, data);
        manifest += std::to_string(data.size()) + " /" + path + "\n";
    }
    WriteFile(folder / "manifest.txt", manifest);
    return folder;
}

// What the window shows. The two screens are one above the other, in the middle and at the same scale.
class Picture {
  public:
    explicit Picture(const std::string& path) {
        CHECK(SaveWindowImage(path.c_str()));
        SDL_Surface* saved = SDL_LoadPNG(path.c_str());
        CHECK(saved);
        surface = SDL_ConvertSurface(saved, SDL_PIXELFORMAT_RGBA32);
        CHECK(surface);
        SDL_DestroySurface(saved);
        CHECK(SDL_RemovePath(path.c_str()));
        scale = std::min(surface->w / kTopWidth, surface->h / (kTopHeight + kTouchHeight));
        CHECK(scale >= 1);
    }
    ~Picture() { SDL_DestroySurface(surface); }
    Picture(const Picture&) = delete;
    Picture& operator=(const Picture&) = delete;

    Color GetTop(int x, int y) const {
        const int left = (surface->w - kTopWidth * scale) / 2;
        const int top = (surface->h - (kTopHeight + kTouchHeight) * scale) / 2;
        const unsigned char* pixel = static_cast<const unsigned char*>(surface->pixels) +
                                     (top + y * scale) * surface->pitch + (left + x * scale) * 4;
        return {pixel[0], pixel[1], pixel[2]};
    }
    Color GetTouch(int x, int y) const { return GetTop(x + (kTopWidth - kTouchWidth) / 2, y + kTopHeight); }

  private:
    SDL_Surface* surface;
    int scale;
};

static void OpenTestWindow() {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    CHECK(OpenWindow("test"));
}

class Session {
  public:
    explicit Session(const std::string& name, int first = 0)
        : folder(MakeFolder(name)), image(name + ".png"), collection(folder / "romfs"),
          viewer(Open(collection), first) {
        RunFrames(1);
    }

    void RunFrames(int count) {
        for (int i = 0; i < count; i++) {
            CHECK(UpdateWindow());
            viewer.RunFrame();
        }
    }

    void Hold(SDL_Scancode key, bool isDown) {
        SDL_Event event{};
        event.type = isDown ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.scancode = key;
        event.key.down = isDown;
        CHECK(SDL_PushEvent(&event));
    }

    void Press(SDL_Scancode key) {
        Hold(key, true);
        RunFrames(1);
        Hold(key, false);
        RunFrames(1);
    }

    void Click(int x, int y) {
        int width = 0;
        int height = 0;
        SDL_Window** windows = SDL_GetWindows(nullptr);
        CHECK(windows && windows[0] && SDL_GetWindowSize(windows[0], &width, &height));
        SDL_free(windows);
        const int scale = std::min(width / kTopWidth, height / (kTopHeight + kTouchHeight));
        for (const bool isDown : {true, false}) {
            SDL_Event event{};
            event.type = isDown ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
            event.button.button = SDL_BUTTON_LEFT;
            event.button.down = isDown;
            event.button.x = static_cast<float>((width - kTouchWidth * scale) / 2 + x * scale);
            event.button.y = static_cast<float>(height / 2 + y * scale);
            CHECK(SDL_PushEvent(&event));
            RunFrames(1);
        }
    }

    Picture Look() const { return Picture(image); }

    // That a plain texture is shown, in the middle of the screen and 30 times as large
    void CheckPlain(int index) const {
        const Picture picture = Look();
        const int grey = GetGrey(index);
        for (const int x : {80, 200, 319}) {
            CHECK((picture.GetTop(x, 0) == Color{grey, grey, grey}));
            CHECK((picture.GetTop(x, 239) == Color{grey, grey, grey}));
        }
        CHECK(picture.GetTop(79, 120) == kBackground && picture.GetTop(320, 120) == kBackground);
    }

    // That the large one is shown, with the pixel at left, top in the corner of the screen
    void CheckBig(int left, int top) const {
        const Picture picture = Look();
        for (int y = 0; y < kTopHeight; y++) {
            for (int x = 0; x < kTopWidth; x++) {
                CHECK(picture.GetTop(x, y) == GetBigPixel(0, left + x, top + y));
            }
        }
    }

    const fs::path folder;

  private:
    static Textures::Collection& Open(Textures::Collection& collection) {
        OpenTestWindow();
        return collection;
    }

    std::string image;
    Textures::Collection collection;
    Textures::Viewer viewer;
};

static void Lists() {
    Textures::Collection collection(MakeFolder("lists") / "romfs");
    CHECK(collection.GetCount() == kClear + 1 && collection.GetFileCount() == 4);
    CHECK(collection.GetName(0) == "actors/a.gar/m.cmb/skin" && collection.GetName(1) == "actors/a.gar/m.cmb/eye");
    CHECK(collection.GetName(kBig) == "big.ctxb/big" && collection.GetName(kClear) == "z/clear.ctxb");
    CHECK(collection.GetFile(2).path == "many.cmb" && collection.GetFile(2).first == kMany);
    CHECK(collection.GetFile(2).count == kManyCount && collection.Get(kClear).file == 3);
    CHECK(collection.Find("eye") == 1 && collection.Find("many.cmb/t12") == kMany + 12);
    CHECK(collection.Find("") == 0 && collection.Find("broken") == -1);
    CHECK(collection.Decode(kBig, 1).size() == kBigWidth * kBigHeight && collection.Decode(0, 0)[0] == GetGrey(0));
    CHECK(Textures::Collection("no such folder").GetCount() == 0);
}

static void Keys() {
    Session session("keys");
    session.CheckPlain(0);
    session.Press(SDL_SCANCODE_RIGHT);
    session.CheckPlain(1);
    session.Press(SDL_SCANCODE_RIGHT);
    session.CheckBig(56, 8);
    session.Press(SDL_SCANCODE_DOWN);
    session.CheckPlain(kMany);
    session.Press(SDL_SCANCODE_E);
    session.CheckPlain(kMany + 100);
    session.Press(SDL_SCANCODE_LEFT);
    session.CheckPlain(kMany + 99);
    session.Press(SDL_SCANCODE_Q);
    session.CheckBig(56, 8);
    session.Press(SDL_SCANCODE_UP);
    session.CheckPlain(0);

    // Round the ends
    session.Press(SDL_SCANCODE_LEFT);
    CHECK(session.Look().GetTop(399, 120) != kBackground); // only the one with alpha is as wide
    session.Press(SDL_SCANCODE_RIGHT);
    session.CheckPlain(0);
    session.Press(SDL_SCANCODE_Q);
    session.CheckPlain(kClear + 1 - 100);
    session.Press(SDL_SCANCODE_E);
    session.CheckPlain(0);
    session.Press(SDL_SCANCODE_UP);
    CHECK(session.Look().GetTop(399, 120) != kBackground);
    session.Press(SDL_SCANCODE_DOWN);
    session.CheckPlain(0);
}

static void Repeats() {
    Session session("repeats", kMany);
    session.Hold(SDL_SCANCODE_RIGHT, true);
    session.RunFrames(24);
    session.CheckPlain(kMany + 1);
    session.RunFrames(1);
    session.CheckPlain(kMany + 2);
    session.RunFrames(3);
    session.CheckPlain(kMany + 2);
    session.RunFrames(1);
    session.CheckPlain(kMany + 3);
    session.Hold(SDL_SCANCODE_RIGHT, false);
    session.RunFrames(30);
    session.CheckPlain(kMany + 3);
}

static void Moves() {
    Session session("moves", kBig);
    session.CheckBig(56, 8);
    session.Hold(SDL_SCANCODE_D, true);
    session.RunFrames(1);
    session.CheckBig(62, 8);
    session.RunFrames(30);
    session.Hold(SDL_SCANCODE_D, false);
    session.CheckBig(112, 8);
    session.Press(SDL_SCANCODE_W);
    session.CheckBig(112, 2);
    session.Press(SDL_SCANCODE_W);
    session.CheckBig(112, 0);

    // Twice as large, around the pixel in the middle
    session.Press(SDL_SCANCODE_I);
    const Picture picture = session.Look();
    for (int y = 0; y < kTopHeight; y++) {
        for (int x = 0; x < kTopWidth; x++) {
            CHECK(picture.GetTop(x, y) == GetBigPixel(0, 212 + x / 2, 60 + y / 2));
        }
    }
    session.Press(SDL_SCANCODE_U);
    session.Press(SDL_SCANCODE_U);
    session.CheckBig(112, 0);

    // The small picture is 160 by 80, from 8, 96.
    session.Click(8, 96);
    session.CheckBig(0, 0);
    session.Click(167, 175);
    session.CheckBig(112, 16);
    session.Click(88, 136);
    session.CheckBig(58, 10);
    session.Click(200, 20);
    session.CheckBig(58, 10);
}

static void Levels() {
    Session session("levels", kBig);
    session.Press(SDL_SCANCODE_J);
    {
        const Picture picture = session.Look();
        for (int y = 0; y < kTopHeight; y++) {
            for (int x = 0; x < kTopWidth; x++) {
                const bool isInside = x >= 72 && x < 328 && y >= 56 && y < 184;
                CHECK(picture.GetTop(x, y) == (isInside ? GetBigPixel(1, x - 72, y - 56) : kBackground));
            }
        }
    }
    session.Press(SDL_SCANCODE_J);
    session.CheckBig(56, 8);
}

static void Alpha() {
    Session session("alpha", kClear);
    for (int mode = 0; mode < 4; mode++) {
        const Picture picture = session.Look();
        for (int y = 20; y < 220; y++) {
            for (int x = 0; x < kTopWidth; x++) {
                const std::array<int, 4> pixel = GetClearPixel(x / 25, (y - 20) / 25);
                const int check = (x / 8 + y / 8) % 2 ? 136 : 88;
                const int alpha = pixel[3];
                Color expected{alpha, alpha, alpha};
                for (int i = 0; i < 3 && mode != 2; i++) {
                    expected[i] = mode == 1 ? pixel[i] : (pixel[i] * alpha + check * (255 - alpha) + 127) / 255;
                }
                CHECK(picture.GetTop(x, y) == expected);
            }
        }
        session.Press(SDL_SCANCODE_K);
    }
}

static void Details() {
    Session session("details", kBig);
    const Color blue{90, 170, 255};
    const Color lit{255, 200, 60};
    const Picture picture = session.Look();
    // The b of big.ctxb
    const char* rows[7] = {"#....", "#....", "####.", "#...#", "#...#", "#...#", "####."};
    for (int y = 0; y < 7; y++) {
        for (int x = 0; x < 5; x++) {
            CHECK(picture.GetTouch(8 + x, 8 + y) == (rows[y][x] == '#' ? blue : kBackground));
        }
    }
    // The small picture, and in it the frame around the part that the top screen shows
    CHECK(picture.GetTouch(8, 96) == GetBigPixel(0, 0, 0) && picture.GetTouch(167, 175) == GetBigPixel(0, 508, 252));
    CHECK(picture.GetTouch(8 + 17, 136) == lit && picture.GetTouch(8 + 16, 136) != lit);
    CHECK(picture.GetTouch(88, 96 + 2) == lit && picture.GetTouch(88, 96 + 1) != lit);
}

// The letters with a tail go below the line the others stand on, and small ones without a stem are lower than capitals.
// Otherwise p looks like P.
static void Letters() {
    const std::string name = "gjpqy_acemnorsuvwxz_bdfhiklt_GJPQY.ctxb";
    const fs::path folder = "made_up_textures_letters";
    fs::remove_all(folder);
    WriteFile(folder / name, MakeTextureFile(Plain("", 1)));
    Textures::Collection collection(folder);
    CHECK(collection.GetCount() == 1);
    OpenTestWindow();
    Textures::Viewer viewer(collection, 0);
    CHECK(UpdateWindow());
    viewer.RunFrame();

    const Picture picture("letters.png");
    for (std::size_t i = 0; i < name.size(); i++) {
        int first = -1;
        int last = -1;
        for (int row = 0; row < 10; row++) {
            for (int column = 0; column < 5; column++) {
                if (picture.GetTouch(8 + 6 * static_cast<int>(i) + column, 8 + row) != kBackground) {
                    first = first < 0 ? row : first;
                    last = row;
                }
            }
        }
        const auto isOneOf = [&](const char* letters) { return std::strchr(letters, name[i]) != nullptr; };
        CHECK(last == (isOneOf("gjpqy") ? 8 : 6));
        CHECK(!isOneOf("gpqyacemnorsuvwxz") || first == 2);
        CHECK(!isOneOf("GJPQYbdfhkl") || first == 0);
    }
}

// A file that is gone when its texture is to be shown
static void Missing() {
    Session session("missing");
    CHECK(fs::remove(session.folder / "romfs" / "many.cmb"));
    session.Press(SDL_SCANCODE_DOWN);
    session.Press(SDL_SCANCODE_DOWN);
    CHECK(session.Look().GetTop(200, 120) == kBackground);
    session.Press(SDL_SCANCODE_UP);
    session.CheckBig(56, 8);
}

static void MakeForProgram() {
    MakeFolder("program");
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"lists", Lists}, {"keys", Keys},       {"repeats", Repeats}, {"moves", Moves},     {"levels", Levels},
        {"alpha", Alpha}, {"details", Details}, {"letters", Letters}, {"missing", Missing}, {"make", MakeForProgram},
    };
    return RunCase(cases, argc, argv);
}
