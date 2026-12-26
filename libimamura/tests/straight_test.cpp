// Compares what a window that the graphics card draws shows with what the pixels say, before and after the scaling.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "drawing.h"
#include "graphics/copies.h"
#include "graphics/device.h"
#include "graphics/pictures.h"
#include "graphics/service.h"
#include "imamura/graphics_requests.h"
#include "imamura/time.h"
#include "imamura/video.h"
#include "keyboard/keyboard.h"
#include "video/window.h"

using namespace Imamura::Graphics;

using Image = std::vector<unsigned char>;

static void Open(int width, int height) {
    OpenDevice();
    Video::HideWindow();
    CHECK(OpenWindow("test") && Video::UsesCard());
    const float density = SDL_GetWindowPixelDensity(Video::GetWindow());
    CHECK(SDL_SetWindowSize(Video::GetWindow(), static_cast<int>(static_cast<float>(width) / density),
                            static_cast<int>(static_cast<float>(height) / density)));
    SDL_SyncWindow(Video::GetWindow());
    CHECK(UpdateWindow());
}

static constexpr int kWide = 2 * kTopHeight;
static constexpr unsigned kTouchPicture = kVideoMemory + 0x200000;
static constexpr unsigned kSizes[2][2] = {{kWide, kTopWidth}, {kTouchHeight, kTouchWidth}};

// Draws a picture in which every pixel differs from its neighbours, for the top screen at twice its height or for the
// touch screen as it is.
static void DrawPicture(bool isTouch, float level = 1) {
    const unsigned address = isTouch ? kTouchPicture : kColor;
    const auto [width, height] = kSizes[isTouch];
    CHECK(FillGraphicsMemory(address, address + width * height * 4, kFillColor, 4));
    CommandWriter writer(kList, 0x40000);
    SetDefaults(writer);
    LoadPlainProgram(writer);
    SetPicture(writer, static_cast<int>(width), static_cast<int>(height));
    writer.Write(kColorAddress, address / 8);
    writer.Write(kDepthTest, 0xF << 8);
    const unsigned access[] = {0, 0xF, 0, 0};
    writer.WriteFollowing(kColorRead, access, 4);
    std::vector<Vertex> vertices = Cover();
    const float colors[3][4] = {{0, 0, level, 1}, {level, 0.5f, 0, 1}, {0.25f, level, 0.5f, 1}};
    for (int i = 0; i < 3; i++) {
        std::copy_n(colors[i], 4, vertices[i].color);
        vertices[i].position[0] += 0.3f; // leaves some of the background
    }
    AddDraw(writer, vertices);
    const unsigned size = writer.Finish();
    CHECK(size != 0 && RunCommandList(kList, size) && GetMissingFeature(0) == nullptr);
}

static Image GetExpected(bool isTouch) {
    Image image((isTouch ? kTouchWidth : kTopWidth) * 240 * 4);
    CHECK(TransferPicture(isTouch ? kTouchPicture : kColor, static_cast<int>(kSizes[isTouch][0]),
                          static_cast<int>(kSizes[isTouch][1]), !isTouch, image.data()));
    return image;
}

static bool Show(bool isTouch) {
    return ShowDrawnPicture(isTouch ? kTouchPicture : kColor, static_cast<int>(kSizes[isTouch][0]),
                            static_cast<int>(kSizes[isTouch][1]), !isTouch, isTouch);
}

// Every pixel of the window. A null image is a black screen.
static void CheckWindow(const Image* top, const Image* touch, int pointerX = -100, int pointerY = -100) {
    SDL_Surface* surface = Video::ReadWindow();
    CHECK(surface);
    const Video::Layout layout = Video::FitScreens(surface->w, surface->h);
    for (int y = 0; y < surface->h; y++) {
        for (int x = 0; x < surface->w; x++) {
            const auto* pixel = static_cast<const unsigned char*>(surface->pixels) + y * surface->pitch + x * 4;
            unsigned char expected[3] = {};
            const auto look = [&](const Image* image, const Video::Area& area, int width) {
                if (image && x >= area.x && x < area.x + area.width && y >= area.y && y < area.y + area.height) {
                    const int column = (x - area.x) / layout.scale;
                    const int row = (y - area.y) / layout.scale;
                    std::copy_n(&(*image)[(row * width + column) * 4], 3, expected);
                }
            };
            look(top, layout.top, kTopWidth);
            look(touch, layout.touch, kTouchWidth);
            // The pointer can reach over the edge of the touch screen.
            const auto find = [&](int place) {
                return static_cast<int>(std::floor(static_cast<float>(place) / static_cast<float>(layout.scale)));
            };
            const int distance = std::max(std::abs(find(x - layout.touch.x) - pointerX),
                                          std::abs(find(y - layout.touch.y) - pointerY));
            if (distance <= 2) {
                std::fill_n(expected, 3, static_cast<unsigned char>(distance == 2 ? 0 : 255));
            }
            if (std::memcmp(pixel, expected, 3) != 0) {
                std::fprintf(stderr, "pixel %d, %d of %d by %d is %d %d %d and not %d %d %d\n", x, y, surface->w,
                             surface->h, pixel[0], pixel[1], pixel[2], expected[0], expected[1], expected[2]);
                CHECK(false);
            }
        }
    }
    SDL_DestroySurface(surface);
}

static void Pictures() {
    Open(400, 480);
    CheckWindow(nullptr, nullptr);
    DrawPicture(false);
    DrawPicture(true);
    const Image top = GetExpected(false);
    const Image touch = GetExpected(true);
    CHECK(top != Image(top.size()) && touch != Image(touch.size()));
    CHECK(Show(false));
    CheckWindow(&top, nullptr);
    CHECK(Show(true));
    CheckWindow(&top, &touch);
    // It shows the picture as it was then.
    DrawPicture(false, 0.5f);
    CheckWindow(&top, &touch);
    const Image darker = GetExpected(false);
    CHECK(darker != top && Show(false));
    CheckWindow(&darker, &touch);
    // Pixels and pictures take turns, and what comes last counts.
    ShowImages(top.data(), nullptr);
    CheckWindow(&top, &touch);
    ShowImages(top.data(), nullptr);
    CHECK(Show(false));
    CheckWindow(&darker, &touch);
    SetScreensBlack(true);
    CheckWindow(nullptr, nullptr);
    SetScreensBlack(false);
    Video::ShowPointer(true, 100, 50);
    CheckWindow(&darker, &touch, 100, 50);
    Video::ShowPointer(true, 0, 239);
    CheckWindow(&darker, &touch, 0, 239);
    Video::ShowPointer(false, 0, 0);

    // One that was filled and not drawn to
    CHECK(FillGraphicsMemory(kColor, kColor + kWide * kTopWidth * 4, 0x112233FF, 4));
    CHECK(Show(false));
    Image plain(top.size());
    for (std::size_t i = 0; i < plain.size(); i++) {
        plain[i] = static_cast<unsigned char>(0xFF332211 >> (8 * (i % 4)));
    }
    CheckWindow(&plain, &touch);
    // These are refused, and the window stays as it is.
    CHECK(!ShowDrawnPicture(kColor, kTopHeight, kTopWidth, true, false));
    DrawPicture(false);
    CHECK(!ShowDrawnPicture(kColor, kWide, kTouchWidth, true, false)); // the first rows of it alone
    CHECK(!ShowDrawnPicture(kColor + 0x100000, kWide, kTopWidth, true, false));
    CheckWindow(&plain, &touch);
}

static void Scaled() {
    Open(1000, 1100); // not a whole number of times
    DrawPicture(false);
    DrawPicture(true);
    const Image top = GetExpected(false);
    const Image touch = GetExpected(true);
    CHECK(Show(false) && Show(true));
    Video::ShowPointer(true, 319, 0);
    CheckWindow(&top, &touch, 319, 0);
    // Without its window, a program goes on, and a new window starts with what comes next.
    CloseWindow();
    CHECK(!Video::UsesCard() && Show(false) && UpdateWindow());
    Open(400, 480);
    CHECK(Show(false) && Show(true));
    CheckWindow(&top, &touch); // handling events has hidden the pointer, because there is no controller
    // The card's window goes with the card.
    CloseGraphics();
    CHECK(!Video::GetWindow() && UpdateWindow());
}

// Shows many pictures while the window is drawn, as a program and its host do.
static void Threads() {
    Open(400, 480);
    static bool ends = false;
    const auto run = [](void*) {
        for (int i = 0; i < 100; i++) {
            DrawPicture(i % 2 != 0, static_cast<float>(i) / 100);
            CHECK(Show(i % 2 != 0));
            SleepFor(1'000'000);
        }
        ends = true;
    };
    CHECK(RunProgram(run, nullptr, 30, [] { CHECK(UpdateWindow()); }) == 0 && ends);
    const Image top = GetExpected(false);
    const Image touch = GetExpected(true);
    CheckWindow(&top, &touch);
}

// The way through the 3DS's requests: a transfer to a place in the main memory, and a swap to that place.
static void Requests() {
    UseManualClock();
    Open(400, 480);
    Handle memory = 0;
    unsigned char place = 0;
    CHECK(GSPGPU_AcquireRight(0) == 0);
    CHECK(GSPGPU_RegisterInterruptRelayQueue(NewEvent(false), 1, &memory, &place) == kFirstRegistration);
    auto* queues = static_cast<GraphicsQueues*>(GetSharedMemory(memory, nullptr));
    constexpr unsigned kScreens[2] = {kMainMemory + 0x1000000, kMainMemory + 0x1100000};
    const auto getBytes = [&](bool isTouch) {
        return static_cast<const unsigned char*>(GetGraphicsMemory(kScreens[isTouch], 4));
    };
    const auto transfer = [&](bool isTouch, unsigned form) {
        const auto [width, height] = kSizes[isTouch];
        CHECK(TransferMemory({isTouch ? kTouchPicture : kColor, kScreens[isTouch], width, height, width, height, 0,
                              form, true, false, false, isTouch ? kNotScaled : kHalfWidth}));
    };
    const auto swap = [&](bool isTouch, unsigned form, unsigned rowSize) {
        ScreenPictures& pictures = queues->screens[0][isTouch];
        pictures.pictures[0] = {0, kScreens[isTouch] - kMainMemory + kProgramMainMemory, 0, rowSize, form, 0, 0};
        GetHead(pictures.head) = 1 << 8;
        RefreshScreens();
    };
    DrawPicture(false);
    DrawPicture(true);
    const Image top = GetExpected(false);
    const Image touch = GetExpected(true);
    transfer(false, 1);
    transfer(true, 0);
    DrawPicture(false, 0.5f); // already the next one
    CheckWindow(nullptr, nullptr);
    swap(false, 0x41, 720);
    swap(true, 0, 960);
    CheckWindow(&top, &touch);
    CHECK(getBytes(false)[0] == 0 && getBytes(true)[0] == 0); // it was never in the memory

    // Something that reads the memory finds it there: the bottom left pixel first, blue in the first byte.
    CHECK(CopyMemory(kScreens[0], kMainMemory + 0x2000000, 240 * 400 * 3));
    const auto* copy = static_cast<const unsigned char*>(GetGraphicsMemory(kMainMemory + 0x2000000, 240 * 400 * 3));
    for (int x = 0; x < kTopWidth; x++) {
        for (int y = 0; y < kTopHeight; y++) {
            const unsigned char* pixel = copy + (x * 240 + 239 - y) * 3;
            const unsigned char* expected = &top[(y * kTopWidth + x) * 4];
            CHECK(pixel[2] == expected[0] && pixel[1] == expected[1] && pixel[0] == expected[2]);
        }
    }
    // It is shown again from there or from the card, all the same, and as rows of another length from the memory.
    ShowImages(Image(top.size()).data(), nullptr);
    swap(false, 0x41, 720);
    CheckWindow(&top, &touch);
    transfer(true, 1);
    swap(true, 0, 960); // what is there has another format, so this is read from the memory
    CHECK(getBytes(true)[0] == touch[239 * kTouchWidth * 4 + 2]);
    // After the program has written there, the memory counts.
    transfer(false, 1);
    CHECK(FillGraphicsMemory(kScreens[0], kScreens[0] + 240 * 400 * 3, 0x302010, 3));
    swap(false, 0x41, 720);
    transfer(true, 0);
    swap(true, 0, 960);
    Image plain(top.size());
    for (std::size_t i = 0; i < plain.size(); i++) {
        plain[i] = static_cast<unsigned char>(0xFF102030 >> (8 * (i % 4)));
    }
    CheckWindow(&plain, &touch);
    // Rows of another length start elsewhere: three bytes further for each column.
    DrawPicture(false);
    transfer(false, 1);
    swap(false, 0x41, 723);
    SDL_Surface* surface = Video::ReadWindow();
    unsigned char red, green, blue;
    const Video::Layout layout = Video::FitScreens(surface->w, surface->h);
    CHECK(SDL_ReadSurfacePixel(surface, layout.top.x + 100 * layout.scale, layout.top.y + 239 * layout.scale, &red,
                               &green, &blue, nullptr));
    const unsigned char* expected = &top[(139 * kTopWidth + 100) * 4];
    CHECK(red == expected[0] && green == expected[1] && blue == expected[2]);
    SDL_DestroySurface(surface);
    // One that overlaps another takes its place.
    CHECK(FindFinished(kScreens[0], {kTopWidth, kTopHeight, 1}));
    CHECK(TransferMemory({kColor, kScreens[0] + 0x1000, kWide, kTopWidth, kWide, kTopWidth, 0, 1, true, false, false,
                          kHalfWidth}));
    CHECK(!FindFinished(kScreens[0], {kTopWidth, kTopHeight, 1}));
    CHECK(FindFinished(kScreens[0] + 0x1000, {kTopWidth, kTopHeight, 1}));
    // A format with fewer colours goes through the memory.
    DrawPicture(false);
    transfer(false, 2);
    swap(false, 0x42, 480);
    Image coarse = top;
    for (std::size_t i = 0; i < coarse.size(); i++) {
        const int bits = i % 4 == 1 ? 6 : 5;
        const int kept = coarse[i] >> (8 - bits);
        coarse[i] = static_cast<unsigned char>(kept << (8 - bits) | kept >> (2 * bits - 8));
    }
    CheckWindow(&coarse, &touch);
}

// The panel for entering text covers the touch screen with the window's own pixels.
static void CheckPanel(const Keyboard::Panel& panel, const Image& top) {
    SDL_Surface* surface = Video::ReadWindow();
    const Video::Layout layout = Video::FitScreens(surface->w, surface->h);
    const Video::Area& area = layout.touch;
    Keyboard::Image image{area.width, area.height, std::vector<unsigned char>(area.width * area.height * 4)};
    panel.Draw(image);
    const auto isSame = [&](int x, int y, const unsigned char* expected) {
        const auto* pixel = static_cast<const unsigned char*>(surface->pixels) + y * surface->pitch + x * 4;
        return std::memcmp(pixel, expected, 3) == 0;
    };
    for (int y = 0; y < area.height; y++) {
        for (int x = 0; x < area.width; x++) {
            CHECK(isSame(area.x + x, area.y + y, &image.pixels[(y * area.width + x) * 4]));
        }
    }
    const unsigned char black[3] = {};
    CHECK(isSame(area.x - 1, area.y + 9, black) && isSame(layout.top.x, layout.top.y, top.data()));
    SDL_DestroySurface(surface);
}

static void Panels() {
    Open(1000, 1100);
    DrawPicture(false);
    const Image top = GetExpected(false);
    CHECK(Show(false));
    const Keyboard::Question question{u"Name", 8, Keyboard::Rule::Anything, {}, {}};
    Keyboard::Panel expected(question);
    static bool isClosed = false;
    CHECK(Keyboard::Open(question, [](bool, const std::u16string&) { isClosed = true; }) && UpdateWindow());
    CheckPanel(expected, top);
    SDL_Event event{};
    event.type = SDL_EVENT_TEXT_INPUT;
    event.text.text = "a";
    CHECK(SDL_PushEvent(&event) && UpdateWindow());
    expected.Type(u'a');
    CheckPanel(expected, top);
    SetScreensBlack(true);
    Video::ShowPointer(true, 100, 50);
    SDL_Surface* surface = Video::ReadWindow();
    const Video::Layout layout = Video::FitScreens(surface->w, surface->h);
    Uint8 red = 0;
    CHECK(SDL_ReadSurfacePixel(surface, layout.touch.x + 100 * layout.scale, layout.touch.y + 50 * layout.scale, &red,
                               nullptr, nullptr, nullptr) && red == 255);
    SDL_DestroySurface(surface);
    Video::ShowPointer(false, 0, 0);
    SetScreensBlack(false);
    // At another size, and in a new window
    CloseWindow();
    Open(400, 480);
    CHECK(Show(false));
    CheckPanel(expected, top);
    event = {};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.scancode = SDL_SCANCODE_ESCAPE;
    event.key.down = true;
    CHECK(SDL_PushEvent(&event) && UpdateWindow() && isClosed);
    CHECK(Show(false));
    CheckWindow(&top, nullptr);
}

int main(int argc, char** argv) {
    const TestCase cases[] = {
        {"pictures", Pictures}, {"scaled", Scaled}, {"threads", Threads}, {"requests", Requests}, {"panels", Panels}};
    return RunCase(cases, argc, argv);
}
