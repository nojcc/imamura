#include "video/window.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <utility>
#include <vector>

#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include "imamura/video.h"
#include "input/input.h"

namespace Imamura {
namespace Video {
namespace {

constexpr int kBytesPerPixel = 4;
constexpr int kBothHeight = kTopHeight + kTouchHeight;

struct Screen {
    int width;
    int height;
    std::vector<unsigned char> pixels = std::vector<unsigned char>(width * height * kBytesPerPixel);
    bool hasChanged = true;
    SDL_Texture* texture = nullptr; // used on the main thread only
};

// Shared by all threads, under the mutex. What has a destructor is never destroyed, because a program may end while
// other threads still run.
std::mutex& mutex = *new std::mutex;
Screen& top = *new Screen{kTopWidth, kTopHeight};
Screen& touch = *new Screen{kTouchWidth, kTouchHeight};
bool isBlack = false;
bool needsDrawing = true;
bool hasPointer = false;
int pointerX = 0;
int pointerY = 0;

// Used on the main thread only.
SDL_Window* window = nullptr;
SDL_Renderer* renderer = nullptr;

bool Fail(const char* what) {
    std::fprintf(stderr, "%s: %s\n", what, SDL_GetError());
    return false;
}

Layout GetLayout() {
    int width = 0;
    int height = 0;
    SDL_GetRenderOutputSize(renderer, &width, &height);
    return FitScreens(width, height);
}

void DrawScreen(Screen& screen, const Area& area) {
    if (screen.hasChanged) {
        SDL_UpdateTexture(screen.texture, nullptr, screen.pixels.data(), screen.width * kBytesPerPixel);
        screen.hasChanged = false;
    }
    const SDL_FRect target{static_cast<float>(area.x), static_cast<float>(area.y), static_cast<float>(area.width),
                           static_cast<float>(area.height)};
    SDL_RenderTexture(renderer, screen.texture, nullptr, &target);
}

// A white square with a black edge, 5 of the touch screen's pixels wide.
void DrawPointer(const Layout& layout) {
    for (auto [color, reach] : {std::pair{0, 2}, std::pair{255, 1}}) {
        const float size = static_cast<float>((2 * reach + 1) * layout.scale);
        const SDL_FRect square{static_cast<float>(layout.touch.x + (pointerX - reach) * layout.scale),
                               static_cast<float>(layout.touch.y + (pointerY - reach) * layout.scale), size, size};
        const Uint8 level = static_cast<Uint8>(color);
        SDL_SetRenderDrawColor(renderer, level, level, level, 255);
        SDL_RenderFillRect(renderer, &square);
    }
}

void Draw() {
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    std::lock_guard lock(mutex);
    needsDrawing = false;
    if (!isBlack) {
        const Layout layout = GetLayout();
        DrawScreen(top, layout.top);
        DrawScreen(touch, layout.touch);
        if (hasPointer) {
            DrawPointer(layout);
        }
    }
}

// While the user drags the window's edge, some systems do not return from handling events, so this draws from inside.
bool SDLCALL OnEvent(void*, SDL_Event* event) {
    if (event->type == SDL_EVENT_WINDOW_EXPOSED && renderer && SDL_IsMainThread()) {
        Draw();
        SDL_RenderPresent(renderer);
    }
    return true;
}

SDL_Texture* CreateTexture(const Screen& screen) {
    SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBX32, SDL_TEXTUREACCESS_STREAMING,
                                             screen.width, screen.height);
    if (texture) {
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
    }
    return texture;
}

// Makes the window as large as a whole scale allows without filling the display.
void ChooseSize() {
    SDL_Rect usable;
    const float density = SDL_GetWindowPixelDensity(window);
    if (density <= 0 || !SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window), &usable)) {
        return;
    }
    const Layout layout = FitScreens(static_cast<int>(usable.w * density * 0.85f),
                                     static_cast<int>(usable.h * density * 0.85f));
    const int width = static_cast<int>(kTopWidth * layout.scale / density);
    const int height = static_cast<int>(kBothHeight * layout.scale / density);
    SDL_SetWindowSize(window, std::max(width, kTopWidth), std::max(height, kBothHeight));
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
}

} // namespace

Layout FitScreens(int width, int height) {
    const int scale = std::max(1, std::min(width / kTopWidth, height / kBothHeight));
    const int y = (height - kBothHeight * scale) / 2;
    return {scale,
            {(width - kTopWidth * scale) / 2, y, kTopWidth * scale, kTopHeight * scale},
            {(width - kTouchWidth * scale) / 2, y + kTopHeight * scale, kTouchWidth * scale, kTouchHeight * scale}};
}

bool FindTouchPixel(float windowX, float windowY, int* x, int* y) {
    if (!window) {
        return false;
    }
    const float density = SDL_GetWindowPixelDensity(window);
    const Layout layout = GetLayout();
    const int column = static_cast<int>(SDL_floorf((windowX * density - layout.touch.x) / layout.scale));
    const int row = static_cast<int>(SDL_floorf((windowY * density - layout.touch.y) / layout.scale));
    *x = std::clamp(column, 0, kTouchWidth - 1);
    *y = std::clamp(row, 0, kTouchHeight - 1);
    return *x == column && *y == row;
}

SDL_Surface* ReadWindow() {
    if (!renderer) {
        return nullptr;
    }
    Draw();
    SDL_Surface* drawn = SDL_RenderReadPixels(renderer, nullptr);
    SDL_Surface* converted = drawn ? SDL_ConvertSurface(drawn, SDL_PIXELFORMAT_RGBA32) : nullptr;
    SDL_DestroySurface(drawn);
    SDL_RenderPresent(renderer);
    return converted;
}

void ShowPointer(bool isVisible, int x, int y) {
    std::lock_guard lock(mutex);
    needsDrawing |= isVisible != hasPointer || (isVisible && (x != pointerX || y != pointerY));
    hasPointer = isVisible;
    pointerX = x;
    pointerY = y;
}

SDL_Window* GetWindow() {
    return window;
}

} // namespace Video

using namespace Video;

bool OpenWindow(const char* title) {
    if (window) {
        return true;
    }
    SDL_SetMainReady();
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        return Fail("The display could not be used");
    }
    window = SDL_CreateWindow(title, kTopWidth, kBothHeight,
                              SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    renderer = window ? SDL_CreateRenderer(window, nullptr) : nullptr;
    top.texture = renderer ? CreateTexture(top) : nullptr;
    touch.texture = renderer ? CreateTexture(touch) : nullptr;
    if (!top.texture || !touch.texture) {
        Fail("The window could not be opened");
        CloseWindow();
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return false;
    }
    SDL_SetWindowMinimumSize(window, kTopWidth, kBothHeight);
    ChooseSize();
    SDL_AddEventWatch(OnEvent, nullptr);
    {
        std::lock_guard lock(mutex);
        top.hasChanged = touch.hasChanged = needsDrawing = true;
    }
    SDL_ShowWindow(window);
    return true;
}

void CloseWindow() {
    const bool wasOpen = touch.texture && top.texture;
    SDL_RemoveEventWatch(OnEvent, nullptr);
    SDL_DestroyRenderer(renderer); // and the textures with it
    SDL_DestroyWindow(window);
    top.texture = touch.texture = nullptr;
    renderer = nullptr;
    window = nullptr;
    if (wasOpen) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
}

bool UpdateWindow() {
    bool isOpen = true;
    bool isExposed = false;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        Input::HandleEvent(event);
        if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
            isOpen = false;
        } else if (event.type == SDL_EVENT_WINDOW_EXPOSED || event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
            isExposed = true;
        }
    }
    Input::Update();
    if (renderer && !(SDL_GetWindowFlags(window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED))) {
        std::unique_lock lock(mutex);
        const bool draw = needsDrawing || isExposed;
        lock.unlock();
        if (draw) {
            Draw();
            SDL_RenderPresent(renderer);
        }
    }
    return isOpen;
}

bool SaveWindowImage(const char* path) {
    SDL_Surface* image = ReadWindow();
    const bool isSaved = image && SDL_SavePNG(image, path);
    SDL_DestroySurface(image);
    return isSaved || Fail("The window's image could not be saved");
}

void ShowImages(const unsigned char* topImage, const unsigned char* touchImage) {
    std::lock_guard lock(mutex);
    for (auto [screen, image] : {std::pair{&top, topImage}, std::pair{&touch, touchImage}}) {
        if (image) {
            std::memcpy(screen->pixels.data(), image, screen->pixels.size());
            screen->hasChanged = needsDrawing = true;
        }
    }
}

void SetScreensBlack(bool value) {
    std::lock_guard lock(mutex);
    needsDrawing |= isBlack != value;
    isBlack = value;
}

} // namespace Imamura
