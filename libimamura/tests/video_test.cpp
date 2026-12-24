// Draws with SDL's software renderer into a window of its dummy video driver, so no display is needed.
#include "imamura/video.h"

#include <thread>
#include <vector>

#include <SDL3/SDL.h>

#include "test.h"
#include "video/window.h"

using namespace Imamura;

typedef std::vector<unsigned char> Image;

static void Open(int width, int height) {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    CHECK(OpenWindow("test"));
    CHECK(SDL_SetWindowSize(Video::GetWindow(), width, height));
    CHECK(UpdateWindow());
}

// An image in which every pixel tells where it is and which screen it belongs to.
static Image MakeImage(int width, int height, unsigned char screen) {
    Image image;
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            for (int value : {x & 0xFF, y, screen + (x >> 8), 0}) {
                image.push_back(static_cast<unsigned char>(value));
            }
        }
    }
    return image;
}

// Checks every pixel of the window against the two images, or against black.
static void CheckWindow(const Image* top, const Image* touch) {
    SDL_Surface* surface = Video::ReadWindow();
    CHECK(surface);
    const Video::Layout layout = Video::FitScreens(surface->w, surface->h);
    for (int y = 0; y < surface->h; y++) {
        const unsigned char* pixel = static_cast<unsigned char*>(surface->pixels) + y * surface->pitch;
        for (int x = 0; x < surface->w; x++, pixel += 4) {
            const unsigned char black[3] = {0, 0, 0};
            const unsigned char* expected = black;
            for (auto [area, image] : {std::pair{layout.top, top}, std::pair{layout.touch, touch}}) {
                if (image && x >= area.x && x < area.x + area.width && y >= area.y && y < area.y + area.height) {
                    const int column = (x - area.x) / layout.scale;
                    const int row = (y - area.y) / layout.scale;
                    expected = &(*image)[(row * (area.width / layout.scale) + column) * 4];
                }
            }
            CHECK(std::memcmp(pixel, expected, 3) == 0);
        }
    }
    SDL_DestroySurface(surface);
}

static void Layout() {
    Video::Layout layout = Video::FitScreens(400, 480);
    CHECK(layout.scale == 1 && layout.top.x == 0 && layout.top.y == 0);
    CHECK(layout.touch.x == 40 && layout.touch.y == 240 && layout.touch.width == 320);
    layout = Video::FitScreens(1920, 1080);
    CHECK(layout.scale == 2 && layout.top.x == 560 && layout.top.y == 60);
    CHECK(layout.touch.x == 640 && layout.touch.y == 540 && layout.touch.height == 480);
    CHECK(Video::FitScreens(1199, 1440).scale == 2);
    CHECK(Video::FitScreens(1200, 1440).scale == 3);
    CHECK(Video::FitScreens(100, 100).scale == 1);
}

static void Pixels() {
    const Image top = MakeImage(kTopWidth, kTopHeight, 0x40);
    const Image touch = MakeImage(kTouchWidth, kTouchHeight, 0x80);
    Open(400, 480);
    ShowImages(top.data(), touch.data());
    CheckWindow(&top, &touch);
    for (auto [width, height] : {std::pair{800, 960}, std::pair{1003, 971}, std::pair{1250, 1500}}) {
        CHECK(SDL_SetWindowSize(Video::GetWindow(), width, height));
        CHECK(UpdateWindow());
        CheckWindow(&top, &touch);
    }
}

static void Update() {
    const Image top = MakeImage(kTopWidth, kTopHeight, 0x40);
    const Image other = MakeImage(kTopWidth, kTopHeight, 0xC0);
    const Image touch = MakeImage(kTouchWidth, kTouchHeight, 0x80);
    ShowImages(top.data(), nullptr); // before there is a window
    Open(400, 480);
    std::thread([&] { ShowImages(nullptr, touch.data()); }).join();
    CheckWindow(&top, &touch);
    ShowImages(other.data(), nullptr);
    CheckWindow(&other, &touch);
    SetScreensBlack(true);
    CheckWindow(nullptr, nullptr);
    ShowImages(top.data(), nullptr);
    CheckWindow(nullptr, nullptr);
    SetScreensBlack(false);
    CheckWindow(&top, &touch);
    CloseWindow();
    CHECK(!Video::ReadWindow());
    Open(800, 960);
    CheckWindow(&top, &touch);
}

static void Touch() {
    int x = 0;
    int y = 0;
    CHECK(!Video::FindTouchPixel(100, 300, &x, &y));
    Open(900, 1000); // scale 2, with 50 pixels free on the left and 20 above
    CHECK(Video::FindTouchPixel(130, 500, &x, &y) && x == 0 && y == 0);
    CHECK(Video::FindTouchPixel(131.9f, 501.9f, &x, &y) && x == 0 && y == 0);
    CHECK(Video::FindTouchPixel(132, 502, &x, &y) && x == 1 && y == 1);
    CHECK(Video::FindTouchPixel(769.5f, 979.5f, &x, &y) && x == 319 && y == 239);
    CHECK(!Video::FindTouchPixel(129.5f, 600, &x, &y) && x == 0 && y == 50);
    CHECK(!Video::FindTouchPixel(770, 980, &x, &y) && x == 319 && y == 239);
    CHECK(!Video::FindTouchPixel(450, 100, &x, &y) && x == 160 && y == 0);
}

static void Close() {
    Open(400, 480);
    SDL_Event event{};
    event.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    CHECK(SDL_PushEvent(&event));
    CHECK(!UpdateWindow());
    CHECK(UpdateWindow());
}

static void Save() {
    const Image top = MakeImage(kTopWidth, kTopHeight, 0x40);
    const char* path = "video_test.png";
    CHECK(!SaveWindowImage(path));
    Open(400, 480);
    ShowImages(top.data(), nullptr);
    CHECK(SaveWindowImage(path));
    SDL_Surface* saved = SDL_LoadPNG(path);
    CHECK(saved && saved->w == 400 && saved->h == 480);
    unsigned char red, green, blue;
    CHECK(SDL_ReadSurfacePixel(saved, 300, 200, &red, &green, &blue, nullptr));
    CHECK(red == 300 - 256 && green == 200 && blue == 0x41);
    SDL_DestroySurface(saved);
    CHECK(SDL_RemovePath(path));
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"layout", Layout}, {"pixels", Pixels}, {"update", Update},
                              {"touch", Touch},   {"close", Close},   {"save", Save}};
    return RunCase(cases, argc, argv);
}
