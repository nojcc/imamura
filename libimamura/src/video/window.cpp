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

#include "graphics/device.h"
#include "graphics/finish.h"
#include "imamura/video.h"
#include "input/input.h"
#include "keyboard/keyboard.h"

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
    SDL_GPUTexture* cardTexture = nullptr; // for a window that the graphics card draws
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
bool staysHidden = false;
bool hasSubsystem = false;
SDL_Window* window = nullptr;
SDL_Renderer* renderer = nullptr; // null when the graphics card draws the window

// Set by OpenWindow and CloseWindow, under the mutex.
SDL_GPUDevice* card = nullptr;
SDL_GPUTexture* pointerColors[2] = {}; // a black pixel and a white one

// The picture of the panel for entering text, in one of these, used on the main thread only
struct {
    int width = 0;
    int height = 0;
    SDL_Texture* texture = nullptr;
    SDL_GPUTexture* cardTexture = nullptr;
} panel;

bool Fail(const char* what) {
    std::fprintf(stderr, "%s: %s\n", what, SDL_GetError());
    return false;
}

Layout GetLayout() {
    int width = 0;
    int height = 0;
    if (renderer) {
        SDL_GetRenderOutputSize(renderer, &width, &height);
    } else {
        SDL_GetWindowSizeInPixels(window, &width, &height);
    }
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

SDL_Texture* CreateTexture(int width, int height) {
    SDL_Texture* texture =
        SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBX32, SDL_TEXTUREACCESS_STREAMING, width, height);
    if (texture) {
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
    }
    return texture;
}

// Covers the touch screen while the panel is open. It has the window's own pixels.
void DrawPanel(const Area& area) {
    bool isNew = false;
    const Keyboard::Image* image = Keyboard::GetImage(area.width, area.height, &isNew);
    if (!image) {
        return;
    }
    if (!panel.texture || panel.width != area.width || panel.height != area.height) {
        SDL_DestroyTexture(panel.texture);
        panel = {area.width, area.height, CreateTexture(area.width, area.height), nullptr};
        isNew = true;
    }
    if (isNew) {
        SDL_UpdateTexture(panel.texture, nullptr, image->pixels.data(), image->width * kBytesPerPixel);
    }
    const SDL_FRect target{static_cast<float>(area.x), static_cast<float>(area.y), static_cast<float>(area.width),
                           static_cast<float>(area.height)};
    SDL_RenderTexture(renderer, panel.texture, nullptr, &target);
}

// The pointer is a white square with a black edge, 5 of the touch screen's pixels wide.
constexpr struct {
    Uint8 level;
    int reach;
} kPointerSquares[] = {{0, 2}, {255, 1}};

Area GetPointerSquare(const Layout& layout, int reach) {
    const int size = (2 * reach + 1) * layout.scale;
    return {layout.touch.x + (pointerX - reach) * layout.scale, layout.touch.y + (pointerY - reach) * layout.scale,
            size, size};
}

void DrawPointer(const Layout& layout) {
    for (const auto& [level, reach] : kPointerSquares) {
        const Area area = GetPointerSquare(layout, reach);
        const SDL_FRect square{static_cast<float>(area.x), static_cast<float>(area.y), static_cast<float>(area.width),
                               static_cast<float>(area.height)};
        SDL_SetRenderDrawColor(renderer, level, level, level, 255);
        SDL_RenderFillRect(renderer, &square);
    }
}

void Draw() {
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    std::lock_guard lock(mutex);
    needsDrawing = false;
    const Layout layout = GetLayout();
    if (!isBlack) {
        DrawScreen(top, layout.top);
        DrawScreen(touch, layout.touch);
    }
    DrawPanel(layout.touch);
    if (hasPointer && (!isBlack || Keyboard::IsOpen())) {
        DrawPointer(layout);
    }
}

// The same with the graphics card

void Clear(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* texture, float level) {
    SDL_GPUColorTargetInfo target{};
    target.texture = texture;
    target.clear_color = {level, level, level, 1};
    target.load_op = SDL_GPU_LOADOP_CLEAR;
    target.store_op = SDL_GPU_STOREOP_STORE;
    SDL_EndGPURenderPass(SDL_BeginGPURenderPass(commands, &target, 1, nullptr));
}

bool Upload(SDL_GPUCommandBuffer* commands, const std::vector<unsigned char>& pixels, SDL_GPUTexture* texture,
            int width, int height) {
    SDL_GPUTransferBufferCreateInfo description{};
    description.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    description.size = static_cast<Uint32>(pixels.size());
    SDL_GPUTransferBuffer* buffer = SDL_CreateGPUTransferBuffer(card, &description);
    void* memory = buffer ? SDL_MapGPUTransferBuffer(card, buffer, false) : nullptr;
    if (memory) {
        std::memcpy(memory, pixels.data(), pixels.size());
        SDL_UnmapGPUTransferBuffer(card, buffer);
        const SDL_GPUTextureTransferInfo source{buffer, 0, 0, 0};
        SDL_GPUTextureRegion target{};
        target.texture = texture;
        target.w = static_cast<Uint32>(width);
        target.h = static_cast<Uint32>(height);
        target.d = 1;
        SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(commands);
        SDL_UploadToGPUTexture(pass, &source, &target, false);
        SDL_EndGPUCopyPass(pass);
    }
    SDL_ReleaseGPUTransferBuffer(card, buffer);
    return memory;
}

// Images that came as pixels go to the card first.
void UploadPixels(SDL_GPUCommandBuffer* commands, Screen& screen) {
    if (screen.hasChanged) {
        screen.hasChanged = !Upload(commands, screen.pixels, screen.cardTexture, screen.width, screen.height);
    }
}

// Scales a texture into a part of a larger one. Every pixel becomes a square of its own colour. What lies outside of
// the larger one, as in a window that is too small, is left out.
void Place(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* texture, int width, int height, SDL_GPUTexture* target,
           int targetWidth, int targetHeight, const Area& area) {
    const int left = std::max(area.x, 0);
    const int upper = std::max(area.y, 0);
    const int right = std::min(area.x + area.width, targetWidth);
    const int lower = std::min(area.y + area.height, targetHeight);
    if (left >= right || upper >= lower) {
        return;
    }
    SDL_GPUBlitInfo blit{};
    blit.source.texture = texture;
    blit.source.x = static_cast<Uint32>((left - area.x) * width / area.width);
    blit.source.y = static_cast<Uint32>((upper - area.y) * height / area.height);
    // Up to the end of the last pixel, even when only a part of it is inside.
    blit.source.w = static_cast<Uint32>(((right - area.x) * width - 1) / area.width + 1) - blit.source.x;
    blit.source.h = static_cast<Uint32>(((lower - area.y) * height - 1) / area.height + 1) - blit.source.y;
    blit.destination.texture = target;
    blit.destination.x = static_cast<Uint32>(left);
    blit.destination.y = static_cast<Uint32>(upper);
    blit.destination.w = static_cast<Uint32>(right - left);
    blit.destination.h = static_cast<Uint32>(lower - upper);
    blit.load_op = SDL_GPU_LOADOP_LOAD;
    blit.filter = SDL_GPU_FILTER_NEAREST;
    SDL_BlitGPUTexture(commands, &blit);
}

void DrawPanelWithCard(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target, int width, int height,
                       const Area& area) {
    bool isNew = false;
    const Keyboard::Image* image = Keyboard::GetImage(area.width, area.height, &isNew);
    if (!image) {
        return;
    }
    if (!panel.cardTexture || panel.width != area.width || panel.height != area.height) {
        SDL_ReleaseGPUTexture(card, panel.cardTexture);
        panel = {area.width, area.height, nullptr, nullptr};
        panel.cardTexture = Graphics::CreateTexture(Graphics::kColorFormat, SDL_GPU_TEXTUREUSAGE_SAMPLER, area.width,
                                                    area.height, 1);
        isNew = true;
    }
    if (!panel.cardTexture || (isNew && !Upload(commands, image->pixels, panel.cardTexture, area.width, area.height))) {
        return;
    }
    Place(commands, panel.cardTexture, area.width, area.height, target, width, height, area);
}

void DrawWithCard(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target, int width, int height) {
    Clear(commands, target, 0);
    const Layout layout = FitScreens(width, height);
    if (!isBlack) {
        for (auto [screen, area] : {std::pair{&top, layout.top}, std::pair{&touch, layout.touch}}) {
            UploadPixels(commands, *screen);
            Place(commands, screen->cardTexture, screen->width, screen->height, target, width, height, area);
        }
    }
    DrawPanelWithCard(commands, target, width, height, layout.touch);
    for (int i = 0; hasPointer && (!isBlack || Keyboard::IsOpen()) && i < 2; i++) {
        Place(commands, pointerColors[i], 1, 1, target, width, height,
              GetPointerSquare(layout, kPointerSquares[i].reach));
    }
}

// Draws the window and shows it. Without a free picture of the window, that is left for the next time.
void Present() {
    if (!card) {
        Draw();
        SDL_RenderPresent(renderer);
        return;
    }
    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(card);
    SDL_GPUTexture* target = nullptr;
    Uint32 width = 0;
    Uint32 height = 0;
    if (!commands || !SDL_AcquireGPUSwapchainTexture(commands, window, &target, &width, &height)) {
        Fail("The window could not be drawn");
    }
    // Pictures from other threads are sent to the card under the mutex too, so they are there before or after.
    const std::lock_guard lock(mutex);
    if (target) {
        DrawWithCard(commands, target, static_cast<int>(width), static_cast<int>(height));
    }
    needsDrawing = !target;
    if (commands) {
        SDL_SubmitGPUCommandBuffer(commands);
    }
}

// While the user drags the window's edge, some systems do not return from handling events, so this draws from inside.
bool SDLCALL OnEvent(void*, SDL_Event* event) {
    if (event->type == SDL_EVENT_WINDOW_EXPOSED && (renderer || card) && SDL_IsMainThread()) {
        Present();
    }
    return true;
}

bool MakeRenderer() {
    renderer = SDL_CreateRenderer(window, nullptr);
    top.texture = renderer ? CreateTexture(top.width, top.height) : nullptr;
    touch.texture = renderer ? CreateTexture(touch.width, touch.height) : nullptr;
    return top.texture && touch.texture;
}

// Lets the graphics card draw the window, if OpenGraphics has found one that can.
bool UseCard() {
    SDL_GPUDevice* device = Graphics::GetDevice();
    if (!device || !SDL_ClaimWindowForGPUDevice(device, window)) {
        return false;
    }
    const std::lock_guard lock(mutex);
    card = device;
    constexpr SDL_GPUTextureUsageFlags kUsage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(card);
    bool isMade = commands;
    for (Screen* screen : {&top, &touch}) {
        screen->cardTexture = Graphics::CreateTexture(Graphics::kColorFormat, kUsage, screen->width, screen->height, 1);
        isMade &= screen->cardTexture != nullptr;
    }
    for (int i = 0; i < 2; i++) {
        pointerColors[i] = Graphics::CreateTexture(Graphics::kColorFormat, kUsage, 1, 1, 1);
        isMade &= pointerColors[i] != nullptr;
        if (isMade) {
            Clear(commands, pointerColors[i], static_cast<float>(kPointerSquares[i].level) / 255);
        }
    }
    return SDL_SubmitGPUCommandBuffer(commands) && isMade;
}

void LeaveCard() {
    const std::lock_guard lock(mutex);
    if (!card) {
        return;
    }
    for (Screen* screen : {&top, &touch}) {
        SDL_ReleaseGPUTexture(card, std::exchange(screen->cardTexture, nullptr));
    }
    for (SDL_GPUTexture*& color : pointerColors) {
        SDL_ReleaseGPUTexture(card, std::exchange(color, nullptr));
    }
    SDL_ReleaseGPUTexture(card, panel.cardTexture);
    panel = {};
    SDL_ReleaseWindowFromGPUDevice(card, window);
    card = nullptr;
}

// Draws the window into a picture of its own, because what is shown can't be read.
SDL_Surface* ReadCardWindow() {
    int width = 0;
    int height = 0;
    SDL_GetWindowSizeInPixels(window, &width, &height);
    SDL_GPUTexture* picture = Graphics::CreateTexture(
        Graphics::kColorFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, width, height, 1);
    SDL_GPUCommandBuffer* commands = picture ? SDL_AcquireGPUCommandBuffer(card) : nullptr;
    SDL_Surface* surface = nullptr;
    if (commands) {
        {
            const std::lock_guard lock(mutex);
            DrawWithCard(commands, picture, width, height);
            SDL_SubmitGPUCommandBuffer(commands);
        }
        const std::vector<unsigned char> pixels = Graphics::ReadPicture(picture, width, height);
        surface = pixels.empty() ? nullptr : SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);
        for (int y = 0; surface && y < height; y++) {
            std::memcpy(static_cast<unsigned char*>(surface->pixels) + y * surface->pitch,
                        &pixels[static_cast<std::size_t>(y) * width * kBytesPerPixel],
                        static_cast<std::size_t>(width) * kBytesPerPixel);
        }
    }
    SDL_ReleaseGPUTexture(card, picture);
    return surface;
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
    if (card) {
        return ReadCardWindow();
    }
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

bool DrawOnScreen(bool isTouch, const std::function<bool(SDL_GPUCommandBuffer*, SDL_GPUTexture*)>& draw) {
    const std::lock_guard lock(mutex);
    Screen& screen = isTouch ? touch : top;
    SDL_GPUCommandBuffer* commands = card ? SDL_AcquireGPUCommandBuffer(card) : nullptr;
    if (!commands) {
        return false;
    }
    const bool isDrawn = draw(commands, screen.cardTexture);
    if (!Graphics::SubmitFinished(commands) || !isDrawn) {
        return false;
    }
    screen.hasChanged = false; // an image from before is not needed any more
    needsDrawing = true;
    return true;
}

bool UsesCard() {
    const std::lock_guard lock(mutex);
    return card;
}

void ShowPointer(bool isVisible, int x, int y) {
    std::lock_guard lock(mutex);
    needsDrawing |= isVisible != hasPointer || (isVisible && (x != pointerX || y != pointerY));
    hasPointer = isVisible;
    pointerX = x;
    pointerY = y;
}

void HideWindow() {
    staysHidden = true;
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
    hasSubsystem = true;
    window = SDL_CreateWindow(title, kTopWidth, kBothHeight,
                              SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    bool isMade = window && UseCard();
    if (window && !isMade) {
        LeaveCard();
        isMade = MakeRenderer();
    }
    if (!isMade) {
        Fail("The window could not be opened");
        CloseWindow();
        return false;
    }
    SDL_SetWindowMinimumSize(window, kTopWidth, kBothHeight);
    ChooseSize();
    SDL_AddEventWatch(OnEvent, nullptr);
    {
        std::lock_guard lock(mutex);
        top.hasChanged = touch.hasChanged = needsDrawing = true;
    }
    if (!staysHidden) {
        SDL_ShowWindow(window);
    }
    return true;
}

void CloseWindow() {
    SDL_RemoveEventWatch(OnEvent, nullptr);
    LeaveCard();
    SDL_DestroyRenderer(renderer); // and the textures with it
    SDL_DestroyWindow(window);
    top.texture = touch.texture = nullptr;
    panel = {};
    renderer = nullptr;
    window = nullptr;
    if (std::exchange(hasSubsystem, false)) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
}

bool UpdateWindow() {
    bool isOpen = true;
    bool isExposed = false;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        Keyboard::HandleEvent(event);
        Input::HandleEvent(event);
        if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
            isOpen = false;
        } else if (event.type == SDL_EVENT_WINDOW_EXPOSED || event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
            isExposed = true;
        }
    }
    Input::Update();
    Keyboard::Update(Input::GetPanelControls(), window);
    if ((renderer || card) && !(SDL_GetWindowFlags(window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED))) {
        std::unique_lock lock(mutex);
        const bool draw = needsDrawing || isExposed || Keyboard::NeedsDrawing();
        lock.unlock();
        if (draw) {
            Present();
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
